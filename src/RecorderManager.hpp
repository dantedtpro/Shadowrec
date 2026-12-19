#pragma once
#include <Geode/Geode.hpp>
#include <windows.h>
#include <string>
#include <atomic>
#include "AudioRingBuffer.hpp"
#include "ProcessAudioCapture.hpp"
#include <utility>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <vector>
#include <memory>
#include <thread>
#include <chrono>
#include <filesystem>

struct VideoFrameJob {
    int pboIndex = -1;
    const void* directPtr = nullptr;
    size_t directSize = 0;
    std::vector<uint8_t> ownedData;
};

struct RingChunkMeta {
    std::chrono::steady_clock::time_point timestamp;
    uint32_t length = 0;
};

struct SessionChapter {
    int64_t timeMs = 0;
    std::string title;
};

// Lock-free SPSC power-of-two float ring buffer (zero mutexes, zero heap allocations on real-time audio threads)
// Uninitialized byte buffer: unlike std::vector it never zero-fills, so pages are only committed as the ring is written.
class RawBuf {
public:
    void resize(size_t n) { m_p = std::make_unique_for_overwrite<uint8_t[]>(n); m_n = n; }
    uint8_t* data() { return m_p.get(); }
    uint8_t const* data() const { return m_p.get(); }
    size_t size() const { return m_n; }
    bool empty() const { return m_n == 0; }
    void clear() { m_p.reset(); m_n = 0; }
    void shrink_to_fit() {}
    void swap(RawBuf& o) { m_p.swap(o.m_p); std::swap(m_n, o.m_n); }
private:
    std::unique_ptr<uint8_t[]> m_p;
    size_t m_n = 0;
};

class RecorderManager {
public:
    static RecorderManager& get();

    bool startSession(std::string const& sessionName, int srcWidth, int srcHeight);
    void stopSession(bool keepRecording, std::string const& suffixTag = "");
    bool saveReplayBuffer(std::string const& customTag = "Replay", bool snapshotInWorker = true,
                          std::chrono::steady_clock::time_point since = {});
    // Attempt clips: the replay saved on death starts where the attempt started (FFmpeg is never restarted).
    void markAttemptStart() { m_attemptStart = std::chrono::steady_clock::now(); }
    std::chrono::steady_clock::time_point attemptStart() const;
    void addChapterMarker(std::string const& title);
    void recoverOrphanedRecordings();

    bool isActive() const { return m_active.load(); }
    bool isWriterIdle() const { return !m_writerRunning.load(std::memory_order_acquire); }
    void setMinimizedPaused(bool paused) { m_minimizedPaused.store(paused); }
    bool isMinimizedPaused() const { return m_minimizedPaused.load(); }
    bool isReplayBufferMode() const { return m_isReplayBuffer.load(); }
    int getTargetFPS() const { return m_fps; }
    int getSrcWidth() const { return m_srcWidth; }
    int getSrcHeight() const { return m_srcHeight; }
    int getOutWidth() const { return m_outWidth; }
    int getOutHeight() const { return m_outHeight; }
    bool isGpuScale() const { return m_gpuScale; }
    bool isNv12Pipeline() const { return m_nv12Pipeline.load(); }
    void handleWindowResize(int newW, int newH);
    size_t getCurrentRamUsageMB() const;
    double getBufferedSeconds() const;
    uint64_t getCapturedFrames() const { return m_capturedFrames.load(std::memory_order_relaxed); }
    bool hasFirstVideoFrameSent() const { return m_firstVideoFrameSent.load(std::memory_order_acquire); }
    void recordAudioDrop() { m_audioDrops.fetch_add(1, std::memory_order_relaxed); }
    uint64_t getAudioDrops() const { return m_audioDrops.load(std::memory_order_relaxed); }
    uint64_t getDroppedOrPaddedFrames() const {
        return m_droppedFrames.load(std::memory_order_relaxed) + m_paddedFrames.load(std::memory_order_relaxed) + m_audioDrops.load(std::memory_order_relaxed);
    }
    std::string getActiveEncoderTag() const;
    void probeHardwareEncoderAsync();
    // Called from the render thread if the NV12 FBO fails at real size: restarts once without NV12.
    void reportGpuNv12RuntimeFailure();
    // Called from the render thread if the GPU downscale FBO fails at real size: restarts once without it.
    void reportGpuScaleRuntimeFailure();
    bool isFFmpegAvailable() const;
    bool isDownloadingFFmpeg() const { return m_downloadingFFmpeg.load(std::memory_order_relaxed); }
    void downloadFFmpegAsync();
    void promptDownloadFFmpegIfMissing();

    // Zero-allocation frame buffer recycling pool
    std::vector<uint8_t> acquireFrameBuffer(size_t byteSize);
    void releaseFrameBuffer(std::vector<uint8_t>&& buf);

    void pushVideoFrame(std::vector<uint8_t>&& rgbData);
    void pushDirectPboFrame(int pboIndex, const void* mappedPtr, size_t byteSize);
    void pushGameAudio(const float* pcmData, size_t sampleCount);
    void pushMicAudio(const float* pcmData, size_t sampleCount);

    static constexpr int kMaxExtraTracks = 3;
    // Per-application tracks (UI meters). Valid only while a session is active.
    bool extraTrackActive(int i) const { return i >= 0 && i < kMaxExtraTracks && m_extraActive[i]; }
    ExtraAudioTrack const& extraTrack(int i) const { return m_extraTracks[i]; }

private:
    RecorderManager() = default;
    ~RecorderManager();

    std::string resolveVideoEncoder();
    bool launchFFmpegAndPipes(std::filesystem::path const& outFile, bool replayToStdout, std::string const& encoderOverride = "");
    std::string buildFFmpegCommand(std::filesystem::path const& outFile, const char* pipeVid, const char* pipeGame, const char* pipeMic, bool replayToStdout, std::string const& resolvedEncoder, std::vector<std::pair<std::string, std::string>> const& extras = {});

    void videoWriterLoop(uint64_t sessionToken);
    void gameAudioWriterLoop();
    void micAudioWriterLoop();
    void replayStdoutReaderLoop();
    void ffmpegWatchdogLoop(uint64_t sessionToken);
    void cleanupHandles();
    void trimReplayBuffer();
    void appendToRingBuffer(const uint8_t* data, size_t len);
    void schedulePipelineRestart(std::string const& warnEs, std::string const& warnEn);
    void markCpuEncoderFallback();

    std::atomic<bool> m_active{false};
    std::atomic<bool> m_writerRunning{false};
    std::atomic<bool> m_minimizedPaused{false};
    std::atomic<bool> m_isReplayBuffer{false};
    std::atomic<bool> m_stopThreads{false};
    std::atomic<bool> m_firstVideoFrameSent{false};
    std::atomic<uint64_t> m_droppedFrames{0};
    std::atomic<uint64_t> m_paddedFrames{0};
    std::atomic<uint64_t> m_audioDrops{0};
    std::atomic<uint64_t> m_capturedFrames{0};
    std::atomic<uint64_t> m_sessionToken{0};

    int m_srcWidth = 0;
    int m_srcHeight = 0;
    int m_outWidth = 0;
    int m_outHeight = 0;
    bool m_gpuScale = false; // frames arrive already shrunk to the output size
    std::atomic<bool> m_nv12Pipeline{false};
    std::atomic<bool> m_resizePending{false};
    std::atomic<int> m_pendingResizeW{0};
    std::atomic<int> m_pendingResizeH{0};
    std::atomic<uint64_t> m_lastResizeReqMs{0};
    std::atomic<bool> m_ffmpegFailed{false};
    std::atomic<bool> m_nv12RuntimeFailed{false};
    std::atomic<bool> m_gpuScaleRuntimeFailed{false};
    int m_fps = 60;
    std::string m_resolvedEncoder = "libx264";
    std::atomic<bool> m_gpuProbeDone{false};
    std::atomic<bool> m_downloadingFFmpeg{false};
    std::string m_probedAutoEncoder = "";
    mutable std::mutex m_probeMutex;
    // Manual GPU encoder failure latch (until GD restarts or the setting changes).
    std::atomic<bool> m_encoderFallback{false};
    std::string m_fallbackSetting;

    HANDLE m_hPipeVideo = INVALID_HANDLE_VALUE;
    HANDLE m_hPipeGameAudio = INVALID_HANDLE_VALUE;
    HANDLE m_hPipeMicAudio = INVALID_HANDLE_VALUE;
    ExtraAudioTrack m_extraTracks[kMaxExtraTracks];
    HANDLE m_hPipeExtra[kMaxExtraTracks] = {INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
    bool m_extraActive[kMaxExtraTracks] = {false, false, false};
    // Set after FFmpeg failed with extra tracks active: record without them until GD restarts.
    std::atomic<bool> m_skipExtras{false};
    // True if the current session asked FFmpeg for extra inputs (even if one failed to start),
    // so a failed FFmpeg launch can retry without them.
    bool m_sessionHadExtras = false;
    // "Direct GPU color": BGRA straight to NVENC/AMF. Disabled until GD restarts if FFmpeg fails with it.
    bool m_usedFastColor = false;
    std::atomic<bool> m_fastColorFailed{false};
    bool retryWithoutExtras();
    HANDLE m_hStdoutRead = INVALID_HANDLE_VALUE;
    PROCESS_INFORMATION m_ffmpegProc{};
    HANDLE m_hJobObject = nullptr;

    std::thread m_videoThread;
    std::thread m_gameAudioThread;
    std::thread m_micAudioThread;
    std::thread m_replayReaderThread;
    std::thread m_watchdogThread;
    std::thread m_resizeThread;

    std::mutex m_poolMutex;
    std::vector<std::vector<uint8_t>> m_framePool;
    std::mutex m_videoMutex;
    std::condition_variable m_videoCv;
    std::deque<VideoFrameJob> m_videoQueue;

    AudioRingBuffer m_gameAudioRing;
    AudioRingBuffer m_micAudioRing;
    std::atomic_flag m_micPushSpin = ATOMIC_FLAG_INIT;
    HANDLE m_hGameAudioEvent = nullptr;
    HANDLE m_hMicAudioEvent = nullptr;

    mutable std::mutex m_replayMutex;
    RawBuf m_ringBuf;
    uint64_t m_ringReadPos = 0;
    uint64_t m_ringWritePos = 0;
    uint64_t m_ringGen = 0; // bumped (under m_replayMutex) whenever positions are rebased
    std::deque<RingChunkMeta> m_ringMeta;
    // Replay reader thread only (copies/swaps under m_replayMutex when needed).
    bool copyRingSnapshot(std::unique_ptr<uint8_t[]>& out, size_t& outSize, std::chrono::steady_clock::time_point since = {});
    std::chrono::steady_clock::time_point m_attemptStart{}; // main thread only
    std::atomic<int> m_snapshotsInFlight{0};

    std::filesystem::path m_tempFile;
    std::string m_currentSessionName;
    std::chrono::steady_clock::time_point m_sessionStartTime{};
    std::mutex m_chaptersMutex;
    std::vector<SessionChapter> m_chapters;
};
