// Runs the net's hidden layers and its finishing-time and VP outputs on the GPU. Game threads
// hand in whole layers of positions; whatever is waiting is fused into one fp16 batch.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

constexpr int kMaxGpuEntries = 1 << 20;  // non-zero features in one request

struct GpuRequest {
    std::vector<int32_t> at;    // position in the request * features + feature, of the non-zero ones
    std::vector<float> value;
    int count = 0;              // positions
    float* hidden = nullptr;    // out: activations of the last hidden layer, per position
    float* finish = nullptr;    // out: optimistic finishing time (in classes) and VP / 100, per position
};

class GpuNet {
public:
    // Reads a weights file of the newer kind; throws if it cannot.
    explicit GpuNet(const std::string& weights);
    ~GpuNet();
    void run(GpuRequest& request);  // blocks until the results are there; any thread
    std::string report() const;     // batches and their mean size
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
