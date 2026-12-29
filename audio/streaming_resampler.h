#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace plc {

// Streaming mono linear-interpolation resampler. Keeps state between calls so
// output is continuous across arbitrary input chunk boundaries.
class StreamingResampler {
public:
    void configure(uint32_t input_rate, uint32_t output_rate = 16000);
    void reset();

    // Appends resampled output samples to out (does not clear out).
    void process(const float* input, size_t count, std::vector<float>& out);

    uint32_t inputRate() const { return input_rate_; }
    uint32_t outputRate() const { return output_rate_; }
    bool passthrough() const { return passthrough_; }

private:
    uint32_t input_rate_ = 0;
    uint32_t output_rate_ = 0;
    bool passthrough_ = false;
    double step_ = 1.0;

    // Next output sample position relative to the first sample of the next
    // processed input chunk. May be in (-1, 0) when interpolation spans chunks.
    double pos_ = 0.0;
    bool has_prev_ = false;
    float prev_ = 0.0f;
};

}  // namespace plc
