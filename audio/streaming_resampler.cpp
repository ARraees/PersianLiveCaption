#include "audio/streaming_resampler.h"

#include <cmath>

namespace plc {

void StreamingResampler::configure(uint32_t input_rate, uint32_t output_rate) {
    input_rate_ = input_rate;
    output_rate_ = output_rate;
    passthrough_ = input_rate > 0 && input_rate == output_rate;
    step_ = (input_rate > 0 && output_rate > 0)
                ? static_cast<double>(input_rate) / static_cast<double>(output_rate)
                : 1.0;
    reset();
}

void StreamingResampler::reset() {
    pos_ = 0.0;
    has_prev_ = false;
    prev_ = 0.0f;
}

void StreamingResampler::process(const float* input, size_t count, std::vector<float>& out) {
    if (!input || count == 0) return;

    if (passthrough_) {
        out.insert(out.end(), input, input + count);
        return;
    }
    if (input_rate_ == 0 || output_rate_ == 0) return;

    const double n = static_cast<double>(count);
    double p = pos_;

    for (;;) {
        if (p < 0.0) {
            // Position lies between the previous chunk's last sample and this chunk's first.
            if (!has_prev_ || p < -1.0) break;
            const double frac = p + 1.0;  // 0 -> prev_, 1 -> input[0]
            const float value = static_cast<float>(prev_ + (input[0] - prev_) * frac);
            out.push_back(value);
            p += step_;
            continue;
        }

        const size_t index = static_cast<size_t>(std::floor(p));
        const double frac = p - static_cast<double>(index);
        if (index + 1 < count) {
            const float value = static_cast<float>(
                input[index] + (input[index + 1] - input[index]) * frac);
            out.push_back(value);
            p += step_;
        } else if (index == count - 1 && frac == 0.0) {
            out.push_back(input[index]);
            p += step_;
        } else {
            break;
        }
    }

    prev_ = input[count - 1];
    has_prev_ = true;
    pos_ = p - n;
}

}  // namespace plc
