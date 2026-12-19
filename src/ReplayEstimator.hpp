#pragma once
// Single source of truth for the Replay Buffer RAM estimate and pre-allocation.
// Used by the popup, the session pre-allocation and the docs so every number agrees.
#include <Geode/Geode.hpp>
#include "ProcessAudioCapture.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>

namespace shadowrec {

inline constexpr size_t kMinReplayRingBytes = 8ull * 1024 * 1024;
inline constexpr size_t kMaxReplayRingBytes = 512ull * 1024 * 1024;
inline constexpr size_t kReplayRoundBytes = 4ull * 1024 * 1024;

// Estimated compressed-video + audio bitrate (Mbps) of the replay stream.
inline double replayEffectiveMbps(int videoMbps, bool useCQP, bool isHevc, int audioKbps, int audioTracks) {
    double v = static_cast<double>(std::max(1, videoMbps)) * (useCQP ? 0.55 : 1.0) * (isHevc ? 0.62 : 1.0);
    double a = static_cast<double>(std::max(1, audioKbps) * std::max(1, audioTracks)) / 1000.0;
    return v + a;
}

// Rounded-up-to-4-MB pre-allocation size, capped to the hard ring limit.
inline size_t replayEstimatedBytes(double effectiveMbps, int seconds) {
    double raw = static_cast<double>(std::max(1, seconds)) * effectiveMbps / 8.0 * 1024.0 * 1024.0 * 1.06;
    if (raw <= static_cast<double>(kMinReplayRingBytes)) return kMinReplayRingBytes;
    if (raw >= static_cast<double>(kMaxReplayRingBytes)) return kMaxReplayRingBytes;
    size_t rounded = static_cast<size_t>(raw);
    rounded = ((rounded + kReplayRoundBytes - 1) / kReplayRoundBytes) * kReplayRoundBytes;
    return std::clamp(rounded, kMinReplayRingBytes, kMaxReplayRingBytes);
}

// User-facing estimate in MB (same formula, not rounded to 4 MB), capped at 512 MB.
inline int replayEstimatedMB(double effectiveMbps, int seconds) {
    double raw = static_cast<double>(std::max(1, seconds)) * effectiveMbps / 8.0 * 1.06;
    if (raw <= static_cast<double>(kMinReplayRingBytes / (1024 * 1024))) return static_cast<int>(kMinReplayRingBytes / (1024 * 1024));
    if (raw >= static_cast<double>(kMaxReplayRingBytes / (1024 * 1024))) return static_cast<int>(kMaxReplayRingBytes / (1024 * 1024));
    return static_cast<int>(std::lround(raw));
}

// Pre-allocation size for the contiguous replay ring: 4 MB aligned, 8..512 MB, and capped to 1/8 of
// currently available physical RAM (the estimate is never allowed below 8 MB or above the hard limit).
inline size_t replayPreallocBytes(double effectiveMbps, int seconds, uint64_t availPhysBytes) {
    size_t bytes = replayEstimatedBytes(effectiveMbps, seconds);
    if (availPhysBytes > 0) {
        size_t safeAvail = static_cast<size_t>(availPhysBytes / 8);
        bytes = std::min(bytes, std::max(kMinReplayRingBytes, safeAvail));
    }
    return std::clamp(bytes, kMinReplayRingBytes, kMaxReplayRingBytes);
}

// Number of audio tracks written to the file: Game + Mic (or 1 mixed) + enabled per-app tracks.
inline int currentAudioTrackCount() {
    auto m = geode::Mod::get();
    if (m->getSettingValue<std::string>("audio-tracks") == "1 Track (Mixed)") return 1;
    int n = 2;
    if (ExtraAudioTrack::isSupported()) {
        for (int i = 1; i <= 3; ++i) {
            auto key = std::format("extra{}-", i);
            if (m->getSettingValue<bool>(key + "enabled") && !m->getSettingValue<std::string>(key + "process").empty()) ++n;
        }
    }
    return n;
}

// Effective replay bitrate from the current mod settings.
inline double currentReplayEffectiveMbps() {
    auto m = geode::Mod::get();
    int videoMbps = std::clamp(static_cast<int>(m->getSettingValue<int64_t>("video-bitrate-mbps")), 2, 80);
    int audioKbps = std::clamp(static_cast<int>(m->getSettingValue<int64_t>("audio-bitrate-kbps")), 96, 320);
    bool useCQP = (m->getSettingValue<std::string>("rate-control") != "Constant Bitrate (CBR)");
    std::string enc = m->getSettingValue<std::string>("video-encoder");
    bool isHevc = (enc == "hevc_nvenc" || enc == "hevc_amf");
    return replayEffectiveMbps(videoMbps, useCQP, isHevc, audioKbps, currentAudioTrackCount());
}

inline int currentReplayEstimatedMB(int seconds) {
    return replayEstimatedMB(currentReplayEffectiveMbps(), seconds);
}

} // namespace shadowrec
