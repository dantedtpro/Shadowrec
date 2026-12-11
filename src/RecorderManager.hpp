#pragma once
#include <Geode/Geode.hpp>
#include <windows.h>
#include <string>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <vector>
#include <thread>
#include <chrono>
#include <filesystem>

struct TimedVideoFrame {
    std::chrono::steady_clock::time_point timestamp;
    std::vector<uint8_t> data;
};

struct TimedAudioChunk {
    std::chrono::steady_clock::time_point timestamp;
    std::vector<float> samples;
};

class RecorderManager {
public:
    static RecorderManager& get();

    bool startSession(std::string const& sessionName, int srcWidth, int srcHeight);
    void stopSession(bool keepRecording, std::string const& suffixTag = "");
    bool saveReplayBuffer(std::string const& customTag = "Replay");

    bool isActive() const { return m_active.load(); }
    bool isReplayBufferMode() const { return m_isReplayBuffer.load(); }
    int getTargetFPS() const { return m_fps; }
    int getSrcWidth() const { return m_srcWidth; }
    int getSrcHeight() const { return m_srcHeight; }
    size_t getCurrentRamUsageMB() const;
    double getBufferedSeconds() const;

    void pushVideoFrame(std::vector<uint8_t>&& rgbaData);
    void pushGameAudio(const float* pcmData, size_t sampleCount);
    void pushMicAudio(const float* pcmData, size_t sampleCount);

private:
    RecorderManager() = default;
    ~RecorderManager();

    bool launchFFmpegAndPipes(std::filesystem::path const& outFile, bool asyncPipes);
    std::string buildFFmpegCommand(std::filesystem::path const& outFile, const char* pipeVid, const char* pipeGame, const char* pipeMic);

    void videoWriterLoop();
    void gameAudioWriterLoop();
    void micAudioWriterLoop();
    void cleanupHandles();
    void trimReplayBuffers();

    std::atomic<bool> m_active{false};
    std::atomic<bool> m_isReplayBuffer{false};
    std::atomic<bool> m_stopThreads{false};

    int m_srcWidth = 0;
    int m_srcHeight = 0;
    int m_fps = 60;

    HANDLE m_hPipeVideo = INVALID_HANDLE_VALUE;
    HANDLE m_hPipeGameAudio = INVALID_HANDLE_VALUE;
    HANDLE m_hPipeMicAudio = INVALID_HANDLE_VALUE;
    PROCESS_INFORMATION m_ffmpegProc{};

    std::thread m_videoThread;
    std::thread m_gameAudioThread;
    std::thread m_micAudioThread;

    std::mutex m_videoMutex;
    std::condition_variable m_videoCv;
    std::deque<std::vector<uint8_t>> m_videoQueue;

    std::mutex m_gameAudioMutex;
    std::condition_variable m_gameAudioCv;
    std::deque<std::vector<float>> m_gameAudioQueue;

    std::mutex m_micAudioMutex;
    std::condition_variable m_micAudioCv;
    std::deque<std::vector<float>> m_micAudioQueue;

    mutable std::mutex m_replayMutex;
    std::deque<TimedVideoFrame> m_replayVideo;
    std::deque<TimedAudioChunk> m_replayGameAudio;
    std::deque<TimedAudioChunk> m_replayMicAudio;
    size_t m_replayBytesUsed = 0;

    std::filesystem::path m_tempFile;
    std::string m_currentSessionName;
};
