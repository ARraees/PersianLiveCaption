#include "audio/wav_reader.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

namespace plc {
namespace {

uint16_t read_u16(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<uint16_t>(b[off]) | (static_cast<uint16_t>(b[off + 1]) << 8);
}

uint32_t read_u32(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<uint32_t>(b[off]) | (static_cast<uint32_t>(b[off + 1]) << 8) |
           (static_cast<uint32_t>(b[off + 2]) << 16) | (static_cast<uint32_t>(b[off + 3]) << 24);
}

}  // namespace

bool loadWav16kMono(const std::string& path, WavAudio& out, std::string& error) {
    out = WavAudio{};
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "Cannot open WAV file: " + path;
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        error = "Not a RIFF/WAVE file: " + path;
        return false;
    }

    bool have_fmt = false;
    uint16_t format = 0;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    uint16_t bits = 0;
    size_t data_off = 0;
    size_t data_size = 0;

    size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const char* id = reinterpret_cast<const char*>(bytes.data() + pos);
        const uint32_t size = read_u32(bytes, pos + 4);
        const size_t payload = pos + 8;
        if (std::memcmp(id, "fmt ", 4) == 0 && payload + 16 <= bytes.size()) {
            format = read_u16(bytes, payload + 0);
            channels = read_u16(bytes, payload + 2);
            sample_rate = read_u32(bytes, payload + 4);
            bits = read_u16(bytes, payload + 14);
            if (format == 0xFFFE && payload + 26 <= bytes.size()) {
                format = read_u16(bytes, payload + 24);  // first field of SubFormat GUID
            }
            have_fmt = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            data_off = payload;
            data_size = std::min<size_t>(size, bytes.size() - payload);
        }
        pos = payload + size + (size & 1u);
    }

    if (!have_fmt || data_size == 0) {
        error = "WAV file is missing fmt or data chunk";
        return false;
    }
    if (channels == 0 || sample_rate == 0) {
        error = "WAV file has invalid format values";
        return false;
    }
    if (!((format == 1 && bits == 16) || (format == 3 && bits == 32))) {
        error = "Unsupported WAV format=" + std::to_string(format) +
                " bits=" + std::to_string(bits) + " (supported: PCM 16-bit, IEEE float 32-bit)";
        return false;
    }

    const size_t bytes_per_sample = bits / 8;
    const size_t frame_bytes = bytes_per_sample * channels;
    const size_t frames = data_size / frame_bytes;
    if (frames == 0) {
        error = "WAV file contains no audio frames";
        return false;
    }

    std::vector<float> mono(frames, 0.0f);
    for (size_t f = 0; f < frames; ++f) {
        double sum = 0.0;
        for (uint16_t c = 0; c < channels; ++c) {
            const size_t off =
                data_off + f * frame_bytes + static_cast<size_t>(c) * bytes_per_sample;
            float v;
            if (format == 1) {
                const int16_t s = static_cast<int16_t>(read_u16(bytes, off));
                v = static_cast<float>(s) / 32768.0f;
            } else {
                float s;
                std::memcpy(&s, bytes.data() + off, sizeof(s));
                v = s;
            }
            sum += v;
        }
        mono[f] = static_cast<float>(sum / channels);
    }

    out.source_sample_rate = sample_rate;
    out.source_channels = channels;
    out.source_bits = bits;
    out.source_format = format;
    out.source_duration = static_cast<double>(frames) / static_cast<double>(sample_rate);

    if (sample_rate == 16000) {
        out.samples = std::move(mono);
    } else {
        const double ratio = static_cast<double>(sample_rate) / 16000.0;
        const size_t out_frames = static_cast<size_t>(std::llround(frames / ratio));
        out.samples.resize(out_frames);
        for (size_t i = 0; i < out_frames; ++i) {
            const double src = static_cast<double>(i) * ratio;
            const size_t i0 = std::min(static_cast<size_t>(src), frames - 1);
            const size_t i1 = std::min(i0 + 1, frames - 1);
            const double frac = src - static_cast<double>(i0);
            out.samples[i] = static_cast<float>(mono[i0] * (1.0 - frac) + mono[i1] * frac);
        }
    }

    error.clear();
    return true;
}

}  // namespace plc
