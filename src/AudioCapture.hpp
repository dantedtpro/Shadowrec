#pragma once
#include <Geode/Geode.hpp>
#include <vector>
#include <string>

struct AudioDeviceInfo {
    int index;
    std::string name;
};

class AudioCapture {
public:
    static AudioCapture& get();

    void init();
    void restartMicrophone();
    void shutdown();

    int getGameSampleRate() const { return m_gameSampleRate; }
    std::vector<AudioDeviceInfo> getAvailableMicrophones();
    std::string getCurrentMicName() const { return m_currentMicName; }
    float getMicPeakLevel() const;
    float getGamePeakLevel() const;

private:
    AudioCapture() = default;
    void initFMODTap();
    void initMicrophone();

    int m_gameSampleRate = 48000;
    bool m_initialized = false;
    std::string m_currentMicName = "Predeterminado de Windows";
    void* m_dspPtr = nullptr;
    void* m_maContext = nullptr;
    void* m_maDevice = nullptr;
};
