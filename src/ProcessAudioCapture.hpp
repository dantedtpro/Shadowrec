#pragma once
// Per-application audio track: WASAPI "Application Loopback" (Windows 10 2004+, build 19041+).
// One ExtraAudioTrack = one capture thread + one ring + one pipe writer thread -> one extra FFmpeg audio input.
// Standalone on purpose (no Geode dependency). Everything degrades to "no extra tracks" if the API is unavailable.
#include "AudioRingBuffer.hpp"
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <algorithm>
#include <cstdint>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

struct AudioProcessCandidate {
    std::string exe;    // e.g. "Discord.exe"
    std::string title;  // a visible window title of that process (UI hint)
};

class ExtraAudioTrack {
public:
    ExtraAudioTrack() = default;
    ~ExtraAudioTrack() { stop(); }
    ExtraAudioTrack(ExtraAudioTrack const&) = delete;
    ExtraAudioTrack& operator=(ExtraAudioTrack const&) = delete;

    // True if the OS supports process loopback (build >= 19041 and ActivateAudioInterfaceAsync present).
    static bool isSupported();
    // Processes owning a visible window (deduplicated by exe name), for the UI picker.
    static std::vector<AudioProcessCandidate> listCandidates();

    // exeName: "Discord" or "Discord.exe" (case-insensitive). The whole process tree of the root process is captured.
    void configure(std::string exeName, std::string title);
    // Starts capture + writer. `pipe` must be a created named pipe (server end); `gate` is set when the first video frame was sent.
    bool start(HANDLE pipe, std::atomic<bool> const* gate);
    // Stops both threads (cancels blocked pipe I/O). Safe to call repeatedly. Does NOT close the pipe.
    void stop();

    // Live volume (0.0 - 5.0), applied in the writer thread: zero cost on the capture path, safe to call from any thread.
    void setVolume(float v) { m_volume.store(std::clamp(v, 0.0f, 5.0f), std::memory_order_relaxed); }
    std::string const& title() const { return m_title; }
    std::string const& exeName() const { return m_exe; }
    bool isAttached() const { return m_attached.load(std::memory_order_relaxed); }
    float peak() const { return m_peak.load(std::memory_order_relaxed); }
    uint64_t drops() const { return m_drops.load(std::memory_order_relaxed); }
    uint64_t silenceFloats() const { return m_silence.load(std::memory_order_relaxed); }

private:
    void captureLoop();
    void writerLoop();
    bool captureSession(DWORD pid);

    std::string m_exe;
    std::string m_title;
    HANDLE m_pipe = INVALID_HANDLE_VALUE;
    std::atomic<bool> const* m_gate = nullptr;

    AudioRingBuffer m_ring;
    HANDLE m_stopEvt = nullptr;
    HANDLE m_dataEvt = nullptr;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_attached{false};
    std::atomic<float> m_peak{0.0f};
    std::atomic<float> m_volume{1.0f};
    std::atomic<uint64_t> m_drops{0};
    std::atomic<uint64_t> m_silence{0};
    std::thread m_capThread;
    std::thread m_wrThread;
};
