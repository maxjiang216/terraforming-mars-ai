#include "gpu_value.hpp"

#include <dlfcn.h>
#include <c10/core/StreamGuard.h>
#include <c10/core/impl/VirtualGuardImpl.h>
#include <ATen/Parallel.h>
#include <ATen/ops/addmm.h>
#include <ATen/ops/empty.h>
#include <c10/core/InferenceMode.h>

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
    ValueRequest* request;
    std::binary_semaphore done{0};
};
}  // namespace

struct GpuValue::Impl {
    int features = 0, hidden = 0, outputs = 0;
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
        if (!in.read(reinterpret_cast<char*>(head), sizeof head) || head[0] != -4) throw std::runtime_error("not a solo net: " + path);
        features = head[1], hidden = head[2], outputs = head[3];
        auto read = [&](std::vector<int64_t> shape) {
            at::Tensor t = at::empty(shape, at::kFloat);
            in.read(static_cast<char*>(t.data_ptr()), t.numel() * 4);
            return t.to(at::kCUDA, at::kHalf);
        };
        w1 = read({features, hidden}), b1 = read({hidden});
        w2 = read({hidden, hidden}), b2 = read({hidden});
        w3 = read({hidden, outputs}), b3 = read({outputs});
        if (!in) throw std::runtime_error("cut short: " + path);
    }

    void infer() {
        c10::InferenceMode guard;
        const c10::impl::VirtualGuardImpl device(c10::DeviceType::CUDA);
        const c10::Stream stream = device.getStreamFromGlobalPool(c10::Device(c10::DeviceType::CUDA, 0));
        const c10::StreamGuard use(stream);
        auto pinned = [](int64_t n, at::ScalarType type) {
            return at::empty({n}, at::TensorOptions().dtype(type).pinned_memory(true));
        };
        at::Tensor host_ids = pinned(kMaxNonZero, at::kInt), value = pinned(kMaxNonZero, at::kHalf);
        at::Tensor out = pinned(int64_t(kMaxCount) * outputs, at::kFloat);
        // Fixed workspaces per CUDA stream. Vary only the views: a long run
        // encounters many different batch sizes, even in a single game.
        const auto half = at::TensorOptions(at::kCUDA).dtype(at::kHalf);
        auto indices = at::empty({kMaxNonZero}, half.dtype(at::kInt));
        auto values = at::empty({kMaxNonZero}, half);
        auto input = at::empty({kMaxCount, features}, half);
        auto layer1 = at::empty({kMaxCount, hidden}, half);
        auto layer2 = at::empty({kMaxCount, hidden}, half);
        auto logits = at::empty({kMaxCount, outputs}, half);
        auto floats = at::empty({kMaxCount, outputs}, half.dtype(at::kFloat));
        std::vector<Pending*> taken;
        for (;;) {
            taken.clear();
            int n = 0, entries = 0;
            {
                std::unique_lock<std::mutex> hold(lock);
                work.wait(hold, [&] { return stop || !queue.empty(); });
                if (queue.empty()) return;
                while (!queue.empty()) {
                    const ValueRequest& r = *queue.front()->request;
                    if (n && (n + r.count > kMaxCount || entries + int(r.at.size()) > kMaxNonZero)) break;
                    n += r.count, entries += static_cast<int>(r.at.size());
                    taken.push_back(queue.front());
                    queue.pop_front();
                }
            }
            int row = 0, e = 0;
            for (Pending* p : taken) {
                const ValueRequest& r = *p->request;
                int32_t* to = host_ids.data_ptr<int32_t>() + e;
                for (size_t i = 0; i < r.at.size(); ++i) to[i] = r.at[i] + row * features;
                std::memcpy(static_cast<uint16_t*>(value.data_ptr()) + e, r.value.data(), r.value.size() * 2);
                row += r.count, e += static_cast<int>(r.at.size());
            }
            auto ids = indices.narrow(0, 0, e), vals = values.narrow(0, 0, e);
            ids.copy_(host_ids.narrow(0, 0, e), true);
            vals.copy_(value.narrow(0, 0, e), true);
            auto x = input.narrow(0, 0, n);
            x.zero_().view({-1}).scatter_(0, ids, vals);
            auto h1 = layer1.narrow(0, 0, n), h2 = layer2.narrow(0, 0, n);
            auto result = logits.narrow(0, 0, n);
            at::addmm_out(h1, b1, x, w1).relu_();
            at::addmm_out(h2, b2, h1, w2).relu_();
            at::addmm_out(result, b3, h2, w3);
            auto converted = floats.narrow(0, 0, n);
            converted.copy_(result);
            out.narrow(0, 0, int64_t(n) * outputs).copy_(converted.view({-1}), true);
            stream.synchronize();
            row = 0;
            for (Pending* p : taken) {
                ValueRequest& r = *p->request;
                r.out.resize(size_t(r.count) * outputs);
                std::memcpy(r.out.data(), out.data_ptr<float>() + int64_t(row) * outputs, r.out.size() * 4);
                row += r.count;
                p->done.release();
            }
            ++batches, positions += n;
        }
    }
};

GpuValue::GpuValue(const std::string& weights) : impl(new Impl) {
    // Wait for the GPU asleep, not spinning: the cores are needed for the games.
    if (auto set = reinterpret_cast<int (*)(unsigned)>(dlsym(RTLD_DEFAULT, "cudaDeviceSetFlags"))) set(4);
    at::set_num_threads(1);
    impl->load(weights);
    for (int t = 0; t < kInferenceThreads; ++t) impl->threads.emplace_back([this] { impl->infer(); });
}

GpuValue::~GpuValue() {
    {
        std::lock_guard<std::mutex> hold(impl->lock);
        impl->stop = true;
    }
    impl->work.notify_all();
    for (auto& t : impl->threads) t.join();
}

void GpuValue::run(ValueRequest& request) {
    if (request.count > kMaxCount || request.at.size() > size_t(kMaxNonZero)) throw std::runtime_error("GPU request too large");
    Pending p{&request};
    {
        std::lock_guard<std::mutex> hold(impl->lock);
        impl->queue.push_back(&p);
    }
    impl->work.notify_one();
    p.done.acquire();
}

std::string GpuValue::report() const {
    const long b = impl->batches, n = impl->positions;
    return "GPU: " + std::to_string(n) + " positions in " + std::to_string(b) + " batches of " + std::to_string(b ? n / b : 0);
}
