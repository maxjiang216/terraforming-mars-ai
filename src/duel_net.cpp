#include "duel_net.hpp"

#include <dlfcn.h>
#include <ATen/Parallel.h>
#include <ATen/ops/_embedding_bag.h>
#include <ATen/ops/addmm.h>
#include <ATen/ops/empty.h>
#include <ATen/ops/index_select.h>
#include <c10/core/InferenceMode.h>
#include <c10/core/StreamGuard.h>
#include <c10/core/impl/VirtualGuardImpl.h>

#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <semaphore>
#include <stdexcept>
#include <thread>

namespace {
constexpr int kInferenceThreads = 2;  // one prepares a batch while the other's is on the GPU
struct Pending {
    DuelRequest* request;
    std::binary_semaphore done{0};
};
}  // namespace

struct DuelGpu::Impl {
    int inputs = 0, hidden = 0, outputs = 0;
    at::Tensor w1, b1, w2, b2, w3, b3;
    std::mutex lock;
    std::condition_variable work;
    std::deque<Pending*> queue;
    bool stop = false;
    std::atomic<long> batches{0}, positions{0};
    std::vector<std::thread> threads;

    void load(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        int32_t head[4];
        if (!in.read(reinterpret_cast<char*>(head), sizeof head) || head[0] != -5) throw std::runtime_error("not a two-player net: " + path);
        inputs = head[1], hidden = head[2], outputs = head[3];
        auto read = [&](std::vector<int64_t> shape) {
            at::Tensor t = at::empty(shape, at::kFloat);
            in.read(static_cast<char*>(t.data_ptr()), t.numel() * 4);
            return t.to(at::kCUDA, at::kHalf);
        };
        w1 = read({inputs, hidden}), b1 = read({hidden});
        w2 = read({hidden, hidden}), b2 = read({hidden});
        w3 = read({hidden, outputs}), b3 = read({outputs});
        if (!in) throw std::runtime_error("cut short: " + path);
    }

    void infer() {
        c10::InferenceMode guard;
        const c10::impl::VirtualGuardImpl device(c10::DeviceType::CUDA);
        const c10::Stream stream = device.getStreamFromGlobalPool(c10::Device(c10::DeviceType::CUDA, 0));
        const c10::StreamGuard use(stream);
        auto pinned = [](int64_t n, at::ScalarType type) { return at::empty({n}, at::TensorOptions().dtype(type).pinned_memory(true)); };
        at::Tensor h_at = pinned(kMaxEntries, at::kInt), h_value = pinned(kMaxEntries, at::kHalf);
        at::Tensor h_start = pinned(kMaxRows, at::kInt), h_base = pinned(kMaxRows, at::kInt);
        at::Tensor out = pinned(int64_t(kMaxRows) * outputs, at::kFloat);
        std::vector<Pending*> taken;
        for (;;) {
            taken.clear();
            int rows = 0, bases = 0, entries = 0;
            {
                std::unique_lock<std::mutex> hold(lock);
                work.wait(hold, [&] { return stop || !queue.empty(); });
                if (queue.empty()) return;
                while (!queue.empty()) {
                    const DuelRequest& r = *queue.front()->request;
                    if (rows && (rows + bases + r.rows() + r.bases > kMaxRows || entries + int(r.at.size()) > kMaxEntries)) break;
                    rows += r.rows(), bases += r.bases, entries += static_cast<int>(r.at.size());
                    taken.push_back(queue.front());
                    queue.pop_front();
                }
            }
            // All base rows first, then all others, entries in the same order.
            int32_t *at = h_at.data_ptr<int32_t>(), *start = h_start.data_ptr<int32_t>(), *owner = h_base.data_ptr<int32_t>();
            auto* value = static_cast<uint16_t*>(h_value.data_ptr());
            int e = 0, row = 0;
            auto copy = [&](const DuelRequest& r, int from, int to) {
                const int first = r.start[from], n = r.start[to] - first;
                for (int k = from; k < to; ++k) start[row++] = e + r.start[k] - first;
                std::memcpy(at + e, r.at.data() + first, size_t(n) * 4);
                std::memcpy(value + e, r.value.data() + first, size_t(n) * 2);
                e += n;
            };
            for (Pending* p : taken) copy(*p->request, 0, p->request->bases);
            int before = 0, k = 0;
            for (Pending* p : taken) {
                const DuelRequest& r = *p->request;
                copy(r, r.bases, r.bases + r.rows());
                for (int b : r.base) owner[k++] = before + b;
                before += r.bases;
            }
            auto up = [](const at::Tensor& t, int n) { return t.narrow(0, 0, n).to(at::kCUDA, /*non_blocking=*/true); };
            const auto ids = up(h_at, e), vals = up(h_value, e), starts = up(h_start, row), owners = up(h_base, rows);
            const auto sums = std::get<0>(at::_embedding_bag(w1, ids, starts, false, 0, false, vals));
            auto h1 = at::index_select(sums.narrow(0, 0, bases), 0, owners);
            h1.add_(sums.narrow(0, bases, rows)).add_(b1).relu_();
            const auto h2 = at::addmm(b2, h1, w2).relu_();
            const auto result = at::addmm(b3, h2, w3).to(at::kFloat);
            out.narrow(0, 0, int64_t(rows) * outputs).copy_(result.view({-1}), true);
            stream.synchronize();
            row = 0;
            for (Pending* p : taken) {
                DuelRequest& r = *p->request;
                r.out.resize(size_t(r.rows()) * outputs);
                std::memcpy(r.out.data(), out.data_ptr<float>() + int64_t(row) * outputs, r.out.size() * 4);
                row += r.rows();
                p->done.release();
            }
            ++batches, positions += rows;
        }
    }
};

DuelGpu::DuelGpu(const std::string& weights) : impl(new Impl) {
    // Wait for the GPU asleep, not spinning: the cores are needed for the games.
    if (auto set = reinterpret_cast<int (*)(unsigned)>(dlsym(RTLD_DEFAULT, "cudaDeviceSetFlags"))) set(4);
    at::set_num_threads(1);
    impl->load(weights);
    for (int t = 0; t < kInferenceThreads; ++t) impl->threads.emplace_back([this] { impl->infer(); });
}
DuelGpu::~DuelGpu() {
    {
        std::lock_guard<std::mutex> hold(impl->lock);
        impl->stop = true;
    }
    impl->work.notify_all();
    for (auto& t : impl->threads) t.join();
}
void DuelGpu::run(DuelRequest& request) {
    if (request.rows() + request.bases > kMaxRows || request.at.size() > size_t(kMaxEntries)) throw std::runtime_error("GPU request too large");
    Pending p{&request};
    {
        std::lock_guard<std::mutex> hold(impl->lock);
        impl->queue.push_back(&p);
    }
    impl->work.notify_one();
    p.done.acquire();
}
std::string DuelGpu::report() const {
    const long b = impl->batches, n = impl->positions;
    return "GPU: " + std::to_string(n) + " positions in " + std::to_string(b) + " batches of " + std::to_string(b ? n / b : 0);
}
