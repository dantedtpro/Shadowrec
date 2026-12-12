#pragma once
#include <Geode/Geode.hpp>
#include <vector>
#include <atomic>
#include <string>
#include <mutex>

struct AudioDeviceInfo {
    int index;
    std::string name;
};

class AudioCapture {
public:
    static AudioCapture& get();

    void init();
    void ensureMicrophoneReady();
    void restartMicrophone();
    void stopMicrophone();
    void shutdown();

    int getGameSampleRate() const { return m_gameSampleRate; }
    bool isMicDeviceRunning() const { return m_micRunning.load(std::memory_order_relaxed); }
    bool isMicHealthy() const;
    void markMicDataReceived();
    void markMicStopped();
    std::vector<AudioDeviceInfo> getAvailableMicrophones();
    std::string getCurrentMicName() const { return m_currentMicName; }
    float getMicPeakLevel() const;
    float getGamePeakLevel() const;

private:
    AudioCapture() = default;
    void initFMODTap();
    void initMicrophone(int selectedIdx, std::string defName);
    std::mutex m_micMutex;
    std::atomic<bool> m_micInitInFlight{false};

    int m_gameSampleRate = 48000;
    bool m_initialized = false;
    std::atomic<bool> m_micRunning{false};
    std::atomic<uint64_t> m_lastMicDataMs{0};
    std::string m_currentMicName = "Windows Default";
    void* m_dspPtr = nullptr;
    void* m_maContext = nullptr;
    void* m_maDevice = nullptr;
};
