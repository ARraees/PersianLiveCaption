#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace plc {

struct WavAudio {
    std::vector<float> samples;  // mono, 16 kHz, [-1, 1]
    uint32_t source_sample_rate = 0;
    uint16_t source_channels = 0;
    uint16_t source_bits = 0;
    uint16_t source_format = 0;  // 1 = PCM, 3 = IEEE float
    double source_duration = 0.0;
};

// Loads a PCM 16-bit or IEEE float 32-bit WAV file, converts to mono and linearly
// resamples to 16 kHz (TinyASR input format). Used by tests and offline tooling.
bool loadWav16kMono(const std::string& path, WavAudio& audio, std::string& error);

}  // namespace plc
