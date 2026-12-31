#include "gpu_net.hpp"

#include <dlfcn.h>
#include <immintrin.h>
#include <c10/core/StreamGuard.h>
#include <c10/core/impl/VirtualGuardImpl.h>
#include <torch/torch.h>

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
constexpr int kMaxBatch = 8192, kMaxNonZero = kMaxGpuEntries;
constexpr int kInferenceThreads = 2;  // one prepares a batch while the other's is on the GPU

struct Pending {
    GpuRequest* request;
    std::binary_semaphore done{0};
};
}  // namespace

struct GpuNet::Impl {
    int features = 0, hidden = 0, times = 0;
    torch::Tensor w1, b1, w2, b2, wt, bt, ws, bs, classes;
    std::mutex lock;
    std::condition_variable work;
    std::deque<Pending*> queue;
    bool stop = false;
    std::atomic<long> batches{0}, positions{0};
    std::vector<std::thread> threads;

    void load(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        int32_t head[5];
        if (!in.read(reinterpret_cast<char*>(head), sizeof head) || head[0] != -2)
            throw std::runtime_error("the GPU needs a net of the newer kind: " + path);
        times = head[1], features = head[2], hidden = head[3];
        const int moves = head[4];
        auto read = [&](std::vector<int64_t> shape) {
            torch::Tensor t = torch::empty(shape, torch::kFloat32);
            in.read(static_cast<char*>(t.data_ptr()), t.numel() * 4);
            return t;
        };
        auto put = [&](torch::Tensor t) { return t.to(torch::kCUDA, torch::kHalf); };
        w1 = put(read({features, hidden})), b1 = put(read({hidden}));
        w2 = put(read({hidden, hidden})), b2 = put(read({hidden}));
        read({hidden, moves}), read({moves});  // move scores stay on the CPU: few moves are legal
        wt = put(read({hidden, times})), bt = put(read({times}));
        ws = put(read({hidden, 1})), bs = put(read({1}));
        if (!in) throw std::runtime_error("cut short: " + path);
        classes = torch::arange(times, torch::TensorOptions(torch::kCUDA).dtype(torch::kFloat32));
    }

    void infer() {
        torch::InferenceMode guard;
        const c10::impl::VirtualGuardImpl device(c10::DeviceType::CUDA);
        const c10::Stream stream = device.getStreamFromGlobalPool(c10::Device(c10::DeviceType::CUDA, 0));
        const c10::StreamGuard use(stream);
        auto pinned = [](int64_t n, torch::Dtype type) {
            return torch::empty({n}, torch::TensorOptions().dtype(type).pinned_memory(true));
        };
        torch::Tensor at = pinned(kMaxNonZero, torch::kInt32), value = pinned(kMaxNonZero, torch::kFloat32);
        torch::Tensor out_h = pinned(int64_t(kMaxBatch) * hidden, torch::kHalf), out_f = pinned(2 * kMaxBatch, torch::kFloat32);
        std::vector<Pending*> taken;
        for (;;) {
            taken.clear();
            int n = 0, entries = 0;
            {
                std::unique_lock<std::mutex> hold(lock);
                work.wait(hold, [&] { return stop || !queue.empty(); });
                if (queue.empty()) return;
                while (!queue.empty()) {
                    GpuRequest& r = *queue.front()->request;
                    if (n && (n + r.count > kMaxBatch || entries + int(r.at.size()) > kMaxNonZero)) break;
                    n += r.count, entries += static_cast<int>(r.at.size());
                    taken.push_back(queue.front());
                    queue.pop_front();
                }
            }
            int row = 0, e = 0;
            for (Pending* p : taken) {
                const GpuRequest& r = *p->request;
                int32_t* to = at.data_ptr<int32_t>() + e;
                for (size_t i = 0; i < r.at.size(); ++i) to[i] = r.at[i] + row * features;
                std::memcpy(value.data_ptr<float>() + e, r.value.data(), r.value.size() * 4);
                row += r.count, e += static_cast<int>(r.at.size());
            }
            auto send = [&](const torch::Tensor& t) { return t.narrow(0, 0, e).to(torch::kCUDA, true); };
            torch::Tensor x = torch::zeros({int64_t(n) * features}, torch::TensorOptions(torch::kCUDA).dtype(torch::kHalf));
            x.scatter_(0, send(at).to(torch::kInt64), send(value).to(torch::kHalf));
            torch::Tensor h = torch::relu(torch::addmm(b1, x.view({n, features}), w1));
            h = torch::relu(torch::addmm(b2, h, w2));
            // The mean of the best quarter of the distribution over finishing times.
            torch::Tensor p = torch::softmax(torch::addmm(bt, h, wt).to(torch::kFloat32), 1);
            torch::Tensor take = torch::minimum(p, (0.25 - (p.cumsum(1) - p)).clamp_min(0));
            torch::Tensor f = torch::stack({(take * classes).sum(1) * 4,
                                            torch::addmm(bs, h, ws).select(1, 0).to(torch::kFloat32)}, 1);
            out_h.narrow(0, 0, int64_t(n) * hidden).copy_(h.reshape({-1}), true);
            out_f.narrow(0, 0, 2 * n).copy_(f.reshape({-1}), true);
            stream.synchronize();
            row = 0;
            for (Pending* p : taken) {
                const GpuRequest& r = *p->request;
                const auto* half = static_cast<const uint16_t*>(out_h.data_ptr()) + int64_t(row) * hidden;
                for (int64_t i = 0; i < int64_t(r.count) * hidden; i += 8)
                    _mm256_storeu_ps(r.hidden + i, _mm256_cvtph_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(half + i))));
                std::memcpy(r.finish, out_f.data_ptr<float>() + 2 * row, r.count * 8);
                row += r.count;
                p->done.release();
            }
            ++batches, positions += n;
        }
    }
};

GpuNet::GpuNet(const std::string& weights) : impl(new Impl) {
    // Wait for the GPU asleep, not spinning: the cores are needed for the games.
    if (auto set = reinterpret_cast<int (*)(unsigned)>(dlsym(RTLD_DEFAULT, "cudaDeviceSetFlags"))) set(4);
    torch::set_num_threads(1);
    impl->load(weights);
    for (int t = 0; t < kInferenceThreads; ++t) impl->threads.emplace_back([this] { impl->infer(); });
}

GpuNet::~GpuNet() {
    {
        std::lock_guard<std::mutex> hold(impl->lock);
        impl->stop = true;
    }
    impl->work.notify_all();
    for (auto& t : impl->threads) t.join();
}

void GpuNet::run(GpuRequest& request) {
    if (request.count > kMaxBatch || request.at.size() > static_cast<size_t>(kMaxNonZero))
        throw std::runtime_error("GPU request too large");
    if (request.at.size() != request.value.size()) throw std::runtime_error("GPU request with unequal lengths");
    Pending p{&request};
    {
        std::lock_guard<std::mutex> hold(impl->lock);
        impl->queue.push_back(&p);
    }
    impl->work.notify_one();
    p.done.acquire();
}

std::string GpuNet::report() const {
    long b = impl->batches, n = impl->positions;
    return "GPU: " + std::to_string(n) + " positions in " + std::to_string(b) + " batches of " +
           std::to_string(b ? n / b : 0);
}
