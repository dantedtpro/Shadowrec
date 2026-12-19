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
    // force=true (shutdown / error paths) always releases the device. force=false is the idle timer:
    // it leaves the mic alone if a session started and requested it while the timer was firing.
    void stopMicrophone(bool force = true);
    void clearMicWanted() { m_micWanted.store(false, std::memory_order_relaxed); }
    void shutdown();

    int getGameSampleRate() const { return m_gameSampleRate; }
    bool isMicDeviceRunning() const { return m_micRunning.load(std::memory_order_relaxed); }
    bool isMicHealthy() const;
    void markMicDataReceived();
    void markMicStopped();
    std::vector<AudioDeviceInfo> getAvailableMicrophones();
    std::string getCurrentMicName() const;
    float getMicPeakLevel() const;
    float getGamePeakLevel() const;

private:
    AudioCapture() = default;
    void initFMODTap();
    void initMicrophone(int selectedIdx, std::string defName);
    void enqueueMicInit();
    std::mutex m_micMutex;
    std::mutex m_micReqMutex;
    bool m_micPending = false;
    bool m_micWorkerRunning = false;
    std::atomic<bool> m_micWanted{false};
    std::atomic<bool> m_micStopping{false};
    mutable std::mutex m_micNameMutex;
    std::mutex m_micListMutex;
    std::vector<AudioDeviceInfo> m_cachedMics;
    std::atomic<uint64_t> m_micCacheMs{0};
    std::atomic<bool> m_micListRefreshing{false};

    int m_gameSampleRate = 48000;
    bool m_initialized = false;
    std::atomic<bool> m_micRunning{false};
    std::atomic<uint64_t> m_lastMicDataMs{0};
    std::string m_currentMicName = "Windows Default";
    void* m_dspPtr = nullptr;
    void* m_maContext = nullptr;
    void* m_maDevice = nullptr;
};
