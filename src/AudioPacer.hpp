#pragma once
#include <windows.h>
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cstddef>
#include "AudioRingBuffer.hpp"

// Writer loop for 48 kHz stereo float tracks that are not the game's own clock (mic, per-app tracks).
// Keeps the track locked to the video timeline: pads gaps with silence, trims anything ahead of real time
// (so delay can never pile up) and, like the video writer, leaves out the time spent minimized.
template <class Write, class Gain>
void runPacedAudioWriter(AudioRingBuffer& ring, std::atomic<bool> const& gate, std::atomic<bool> const& paused,
                         std::atomic<bool> const& stop, HANDLE dataEvt, Gain gain, Write write) {
    constexpr size_t kPerSec = 96000;       // floats per second
    constexpr size_t kMaxAhead = 4800;      // 50 ms
    constexpr size_t kMaxBehind = 14400;    // 150 ms (late callbacks are normal below this)
    constexpr size_t kChunk = 4096;         // even: keeps L/R aligned
    float buf[kChunk];

    // Start gate: nothing before the first video frame entered FFmpeg
    while (!stop.load() && !gate.load(std::memory_order_acquire)) {
        ring.pop(buf, kChunk);
        WaitForSingleObject(dataEvt, 5);
    }

    auto origin = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point pauseStart;
    bool wasPaused = false;
    size_t written = 0;

    while (!stop.load()) {
        bool isPaused = paused.load(std::memory_order_relaxed);
        if (isPaused) {
            if (!wasPaused) { pauseStart = std::chrono::steady_clock::now(); wasPaused = true; }
            ring.pop(buf, kChunk);
            WaitForSingleObject(dataEvt, 10);
            continue;
        }
        if (wasPaused) { origin += std::chrono::steady_clock::now() - pauseStart; wasPaused = false; }

        double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - origin).count();
        size_t expected = static_cast<size_t>(el * (kPerSec / 2)) * 2;

        size_t queued = ring.size();
        if (written + queued + kMaxBehind < expected) { // real gap: silence first, so live audio lands at "now"
            size_t z = std::min(kChunk, expected - written - queued) & ~size_t(1);
            std::fill_n(buf, z, 0.0f);
            if (!write(buf, z)) return;
            written += z;
            continue;
        }
        size_t n = ring.pop(buf, kChunk);
        if (n == 0) { WaitForSingleObject(dataEvt, 8); continue; }
        size_t limit = expected + kMaxAhead;
        size_t use = written >= limit ? 0 : std::min(n, limit - written) & ~size_t(1);
        if (!use) continue;
        float g = gain();
        if (g != 1.0f) for (size_t i = 0; i < use; ++i) buf[i] *= g;
        if (!write(buf, use)) return;
        written += use;
    }

    // Drain what is left
    for (size_t n; (n = ring.pop(buf, kChunk)) != 0;) {
        float g = gain();
        if (g != 1.0f) for (size_t i = 0; i < n; ++i) buf[i] *= g;
        if (!write(buf, n)) return;
    }
}
