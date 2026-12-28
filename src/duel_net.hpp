// The two-player net on the GPU. All positions of one search share most inputs, so a request
// holds a few base positions in full and the rest as differences from one of them. Requests of
// many game threads are fused into one fp16 batch.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct DuelRequest {
    // Rows 0 .. bases-1 are base positions, the others differences. Row r has entries start[r] .. start[r+1]-1.
    std::vector<int32_t> at;
    std::vector<uint16_t> value;   // half precision
    std::vector<int32_t> start{0};
    std::vector<int32_t> base;     // of each other row
    int bases = 0;
    std::vector<float> out;        // raw outputs of the other rows
    void clear() { at.clear(), value.clear(), start.assign(1, 0), base.clear(), bases = 0; }
    int rows() const { return static_cast<int>(base.size()); }
};

class DuelGpu {
public:
    explicit DuelGpu(const std::string& weights);
    ~DuelGpu();
    void run(DuelRequest& request);  // blocks; any thread
    std::string report() const;
    static constexpr int kMaxRows = 16384, kMaxEntries = 64 * kMaxRows;  // of a fused batch; a request must fit
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
