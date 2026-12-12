#pragma once
#include <atomic>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cstddef>

class AudioRingBuffer {
public:
    static constexpr size_t kCapacity = 131072; // 128K floats = 512 KB (~1.36s of 48kHz stereo)
    static constexpr size_t kMask = kCapacity - 1;

    void allocate() {
        if (m_buf.size() != kCapacity) {
            m_buf.assign(kCapacity, 0.0f);
        }
        reset();
    }

    void release() {
        reset();
        m_buf.clear();
        m_buf.shrink_to_fit();
    }

    void reset() {
        m_readIdx.store(0, std::memory_order_relaxed);
        m_writeIdx.store(0, std::memory_order_relaxed);
    }

    size_t size() const {
        return m_writeIdx.load(std::memory_order_acquire) - m_readIdx.load(std::memory_order_relaxed);
    }

    bool push(const float* data, size_t count) {
        if (m_buf.empty() || count == 0 || count >= kCapacity) return false;
        size_t w = m_writeIdx.load(std::memory_order_relaxed);
        size_t r = m_readIdx.load(std::memory_order_acquire);
        size_t used = w - r;
        if (used + count > kCapacity) return false;

        size_t wOff = w & kMask;
        size_t first = std::min(count, kCapacity - wOff);
        std::memcpy(m_buf.data() + wOff, data, first * sizeof(float));
        if (count > first) {
            std::memcpy(m_buf.data(), data + first, (count - first) * sizeof(float));
        }
        m_writeIdx.store(w + count, std::memory_order_release);
        return true;
    }

    size_t pop(float* out, size_t maxCount) {
        if (m_buf.empty() || maxCount == 0) return 0;
        size_t r = m_readIdx.load(std::memory_order_relaxed);
        size_t w = m_writeIdx.load(std::memory_order_acquire);
        size_t avail = w - r;
        if (avail == 0) return 0;

        size_t toRead = std::min(avail, maxCount);
        size_t rOff = r & kMask;
        size_t first = std::min(toRead, kCapacity - rOff);
        std::memcpy(out, m_buf.data() + rOff, first * sizeof(float));
        if (toRead > first) {
            std::memcpy(out + first, m_buf.data(), (toRead - first) * sizeof(float));
        }
        m_readIdx.store(r + toRead, std::memory_order_release);
        return toRead;
    }

private:
    std::vector<float> m_buf;
    alignas(64) std::atomic<size_t> m_writeIdx{0};
    alignas(64) std::atomic<size_t> m_readIdx{0};
};
