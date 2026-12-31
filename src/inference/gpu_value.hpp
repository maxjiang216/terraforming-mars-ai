// The value net of the real solo game on the GPU. Game threads hand in the positions of a whole
// search at once; whatever is waiting is fused into one fp16 batch. Only the outputs come back.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ValueRequest {
    std::vector<int32_t> at;      // position in the request * features + feature, of the non-zero ones
    std::vector<uint16_t> value;  // half precision
    int count = 0;                // positions
    std::vector<float> out;       // raw outputs, per position
};

class GpuValue {
public:
    explicit GpuValue(const std::string& weights);  // a file of train/solo_net.py; throws if it cannot
    ~GpuValue();
    void run(ValueRequest& request);  // blocks until the results are there; any thread
    std::string report() const;
    static constexpr int kMaxCount = 8192, kMaxNonZero = 192 * kMaxCount;  // of one request
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
