#pragma once
#include <Geode/Geode.hpp>
#include <windows.h>
#include <string>
#include <atomic>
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

class RecorderManager {
public:
    static RecorderManager& get();

    bool startSession(std::string const& sessionName, int srcWidth, int srcHeight);
    void stopSession(bool keepRecording, std::string const& suffixTag = "");
    bool saveReplayBuffer(std::string const& customTag = "Replay");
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
    bool isNv12Pipeline() const { return m_nv12Pipeline.load(); }
    void handleWindowResize(int newW, int newH);
    size_t getCurrentRamUsageMB() const;
    double getBufferedSeconds() const;
    uint64_t getDroppedOrPaddedFrames() const {
        return m_droppedFrames.load(std::memory_order_relaxed) + m_paddedFrames.load(std::memory_order_relaxed);
    }
    std::string getActiveEncoderTag() const;
    void probeHardwareEncoderAsync();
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

private:
    RecorderManager() = default;
    ~RecorderManager();

    std::string resolveVideoEncoder();
    bool launchFFmpegAndPipes(std::filesystem::path const& outFile, bool replayToStdout, std::string const& encoderOverride = "");
    std::string buildFFmpegCommand(std::filesystem::path const& outFile, const char* pipeVid, const char* pipeGame, const char* pipeMic, bool replayToStdout, std::string const& resolvedEncoder);

    void videoWriterLoop();
    void gameAudioWriterLoop();
    void micAudioWriterLoop();
    void replayStdoutReaderLoop();
    void ffmpegWatchdogLoop();
    void cleanupHandles();
    void trimReplayBuffer();

    std::atomic<bool> m_active{false};
    std::atomic<bool> m_writerRunning{false};
    std::atomic<bool> m_minimizedPaused{false};
    std::atomic<bool> m_isReplayBuffer{false};
    std::atomic<bool> m_stopThreads{false};
    std::atomic<bool> m_firstVideoFrameSent{false};
    std::atomic<uint64_t> m_droppedFrames{0};
    std::atomic<uint64_t> m_paddedFrames{0};

    int m_srcWidth = 0;
    int m_srcHeight = 0;
    int m_outWidth = 0;
    int m_outHeight = 0;
    std::atomic<bool> m_nv12Pipeline{false};
    std::atomic<bool> m_resizePending{false};
    std::atomic<int> m_pendingResizeW{0};
    std::atomic<int> m_pendingResizeH{0};
    std::atomic<uint64_t> m_lastResizeReqMs{0};
    std::atomic<bool> m_ffmpegFailed{false};
    int m_fps = 60;
    std::string m_resolvedEncoder = "libx264";
    std::atomic<bool> m_gpuProbeDone{false};
    std::atomic<bool> m_downloadingFFmpeg{false};
    std::string m_probedAutoEncoder = "";
    mutable std::mutex m_probeMutex;

    HANDLE m_hPipeVideo = INVALID_HANDLE_VALUE;
    HANDLE m_hPipeGameAudio = INVALID_HANDLE_VALUE;
    HANDLE m_hPipeMicAudio = INVALID_HANDLE_VALUE;
    HANDLE m_hStdoutRead = INVALID_HANDLE_VALUE;
    PROCESS_INFORMATION m_ffmpegProc{};

    std::thread m_videoThread;
    std::thread m_gameAudioThread;
    std::thread m_micAudioThread;
    std::thread m_replayReaderThread;
    std::thread m_watchdogThread;

    std::mutex m_poolMutex;
    std::vector<std::vector<uint8_t>> m_framePool;
    std::mutex m_audioPoolMutex;
    std::vector<std::vector<float>> m_audioPool;

    std::mutex m_videoMutex;
    std::condition_variable m_videoCv;
    std::deque<VideoFrameJob> m_videoQueue;

    std::mutex m_gameAudioMutex;
    std::condition_variable m_gameAudioCv;
    std::deque<std::vector<float>> m_gameAudioQueue;

    std::mutex m_micAudioMutex;
    std::condition_variable m_micAudioCv;
    std::deque<std::vector<float>> m_micAudioQueue;

    mutable std::mutex m_replayMutex;
    std::vector<uint8_t> m_ringBuf;
    uint64_t m_ringReadPos = 0;
    uint64_t m_ringWritePos = 0;
    std::deque<RingChunkMeta> m_ringMeta;
    void appendToRingBuffer(const uint8_t* data, size_t len);

    std::filesystem::path m_tempFile;
    std::string m_currentSessionName;
    std::chrono::steady_clock::time_point m_sessionStartTime{};
    std::mutex m_chaptersMutex;
    std::vector<SessionChapter> m_chapters;
};
