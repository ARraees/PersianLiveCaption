#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace plc {

// Bounded single-producer / single-consumer ring buffer for mono float audio.
//
// Producer: OBS audio callback thread. Consumer: speech worker thread.
// All operations are wait-free and never allocate; on overflow the producer
// drops the newest samples and accounts for them.
class AudioRingBuffer {
public:
    AudioRingBuffer() = default;

    // Must only be called while no producer/consumer is active.
    void reset(size_t capacity_samples);

    // Producer thread only. Returns the number of samples actually written.
    size_t write(const float* samples, size_t count) noexcept;

    // Consumer thread only. Returns the number of samples copied to out.
    size_t read(float* out, size_t max_count) noexcept;

    size_t capacity() const noexcept { return capacity_; }
    size_t available() const noexcept;
    uint64_t droppedSamples() const noexcept {
        return dropped_.load(std::memory_order_relaxed);
    }

private:
    std::vector<float> buffer_;
    size_t capacity_ = 0;

    // Monotonic sample counters. The usable window is [read_pos, write_pos).
    std::atomic<uint64_t> write_pos_{0};
    std::atomic<uint64_t> read_pos_{0};
    std::atomic<uint64_t> dropped_{0};
};

}  // namespace plc
