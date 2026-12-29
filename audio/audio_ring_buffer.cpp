#include "audio/audio_ring_buffer.h"

#include <algorithm>

namespace plc {

void AudioRingBuffer::reset(size_t capacity_samples) {
    capacity_ = capacity_samples;
    buffer_.assign(capacity_samples, 0.0f);
    write_pos_.store(0, std::memory_order_relaxed);
    read_pos_.store(0, std::memory_order_relaxed);
    dropped_.store(0, std::memory_order_relaxed);
}

size_t AudioRingBuffer::write(const float* samples, size_t count) noexcept {
    if (!samples || count == 0 || capacity_ == 0) return 0;

    const uint64_t write_pos = write_pos_.load(std::memory_order_relaxed);
    const uint64_t read_pos = read_pos_.load(std::memory_order_acquire);
    const uint64_t used = write_pos - read_pos;
    const size_t space = used >= capacity_ ? 0 : capacity_ - static_cast<size_t>(used);
    const size_t to_write = std::min(count, space);

    if (to_write > 0) {
        size_t offset = static_cast<size_t>(write_pos % capacity_);
        const size_t first = std::min(to_write, capacity_ - offset);
        std::copy_n(samples, first, buffer_.data() + offset);
        if (to_write > first) {
            std::copy_n(samples + first, to_write - first, buffer_.data());
        }
        write_pos_.store(write_pos + to_write, std::memory_order_release);
    }
    if (to_write < count) {
        dropped_.fetch_add(count - to_write, std::memory_order_relaxed);
    }
    return to_write;
}

size_t AudioRingBuffer::read(float* out, size_t max_count) noexcept {
    if (!out || max_count == 0 || capacity_ == 0) return 0;

    const uint64_t read_pos = read_pos_.load(std::memory_order_relaxed);
    const uint64_t write_pos = write_pos_.load(std::memory_order_acquire);
    const uint64_t available = write_pos - read_pos;
    const size_t to_read = static_cast<size_t>(std::min<uint64_t>(available, max_count));

    if (to_read > 0) {
        size_t offset = static_cast<size_t>(read_pos % capacity_);
        const size_t first = std::min(to_read, capacity_ - offset);
        std::copy_n(buffer_.data() + offset, first, out);
        if (to_read > first) {
            std::copy_n(buffer_.data(), to_read - first, out + first);
        }
        read_pos_.store(read_pos + to_read, std::memory_order_release);
    }
    return to_read;
}

size_t AudioRingBuffer::available() const noexcept {
    const uint64_t write_pos = write_pos_.load(std::memory_order_acquire);
    const uint64_t read_pos = read_pos_.load(std::memory_order_acquire);
    const uint64_t used = write_pos - read_pos;
    return used > capacity_ ? capacity_ : static_cast<size_t>(used);
}

}  // namespace plc
