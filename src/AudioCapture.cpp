#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_DECODING
#include "miniaudio.h"

#include "AudioCapture.hpp"
#include "RecorderManager.hpp"
#include "Localization.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

using namespace geode::prelude;

static std::atomic<float> s_micPeakShared{0.0f};
static std::atomic<float> s_gamePeakShared{0.0f};

float AudioCapture::getMicPeakLevel() const { return s_micPeakShared.load(); }
float AudioCapture::getGamePeakLevel() const { return s_gamePeakShared.load(); }

static FMOD_RESULT F_CALLBACK fmodCaptureCallback(
    FMOD_DSP_STATE*, float* inbuffer, float* outbuffer,
    unsigned int length, int inchannels, int* outchannels
) {
    size_t totalSamples = static_cast<size_t>(length) * inchannels;
    std::memcpy(outbuffer, inbuffer, totalSamples * sizeof(float));
    if (outchannels) *outchannels = inchannels;
    if (inchannels < 2) return FMOD_OK;

    float gameVol = static_cast<float>(Mod::get()->getSettingValue<double>("game-volume"));
    float maxPeak = 0.0f;

    auto& rec = RecorderManager::get();
    if (rec.isActive()) {
        std::vector<float> stereo(length * 2);
        for (unsigned int i = 0; i < length; ++i) {
            float l = std::clamp(inbuffer[i * inchannels] * gameVol, -1.0f, 1.0f);
            float r = std::clamp(inbuffer[i * inchannels + 1] * gameVol, -1.0f, 1.0f);
            stereo[i * 2] = l;
            stereo[i * 2 + 1] = r;
            maxPeak = std::max(maxPeak, std::max(std::abs(l), std::abs(r)));
        }
        rec.pushGameAudio(stereo.data(), stereo.size());

        if (!Mod::get()->getSettingValue<bool>("record-mic")) {
            std::vector<float> silence(length, 0.0f);
            rec.pushMicAudio(silence.data(), silence.size());
        }
    } else {
        for (unsigned int i = 0; i < length; ++i) {
            maxPeak = std::max(maxPeak, std::abs(inbuffer[i * inchannels] * gameVol));
        }
    }

    s_gamePeakShared.store(std::min(1.0f, maxPeak));
    return FMOD_OK;
}

static void micDataCallback(ma_device*, void*, const void* pInput, ma_uint32 frameCount) {
    if (!pInput) return;

    float micVol = static_cast<float>(Mod::get()->getSettingValue<double>("mic-volume"));
    float gateThreshold = static_cast<float>(Mod::get()->getSettingValue<double>("mic-noise-gate"));
    const float* in = static_cast<const float*>(pInput);

    float blockPeak = 0.0f;
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        blockPeak = std::max(blockPeak, std::abs(in[i]));
    }

    bool micEnabled = Mod::get()->getSettingValue<bool>("record-mic");
    bool gateOpen = micEnabled && (blockPeak >= gateThreshold);
    s_micPeakShared.store(gateOpen ? std::min(1.0f, blockPeak * micVol) : 0.0f);

    auto& rec = RecorderManager::get();
    if (!rec.isActive() || !micEnabled) return;

    std::vector<float> processed(frameCount, 0.0f);
    if (gateOpen) {
        for (ma_uint32 i = 0; i < frameCount; ++i) {
            processed[i] = std::clamp(in[i] * micVol, -1.0f, 1.0f);
        }
    }
    rec.pushMicAudio(processed.data(), processed.size());
}

AudioCapture& AudioCapture::get() {
    static AudioCapture instance;
    return instance;
}

void AudioCapture::init() {
    if (m_initialized) return;
    initFMODTap();
    initMicrophone();
    m_initialized = true;
}

void AudioCapture::initFMODTap() {
    auto engine = FMODAudioEngine::sharedEngine();
    if (!engine || !engine->m_system) return;

    int sampleRate = 48000;
    engine->m_system->getSoftwareFormat(&sampleRate, nullptr, nullptr);
    m_gameSampleRate = sampleRate;

    FMOD_DSP_DESCRIPTION dspDesc{};
    std::strncpy(dspDesc.name, "ShadowRecTap", sizeof(dspDesc.name) - 1);
    dspDesc.version = 0x00010000;
    dspDesc.numinputbuffers = 1;
    dspDesc.numoutputbuffers = 1;
    dspDesc.read = fmodCaptureCallback;

    FMOD::DSP* dsp = nullptr;
    if (engine->m_system->createDSP(&dspDesc, &dsp) == FMOD_OK && dsp) {
        FMOD::ChannelGroup* masterGroup = nullptr;
        if (engine->m_system->getMasterChannelGroup(&masterGroup) == FMOD_OK && masterGroup) {
            masterGroup->addDSP(FMOD_CHANNELCONTROL_DSP_TAIL, dsp);
            m_dspPtr = dsp;
        }
    }
}

std::vector<AudioDeviceInfo> AudioCapture::getAvailableMicrophones() {
    std::vector<AudioDeviceInfo> result;
    result.push_back({ -1, Localization::tr("win_default") });

    ma_context context;
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) return result;

    ma_device_info* pCaptureInfos = nullptr;
    ma_uint32 captureCount = 0;
    if (ma_context_get_devices(&context, nullptr, nullptr, &pCaptureInfos, &captureCount) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < captureCount; ++i) {
            result.push_back({ static_cast<int>(i), std::string(pCaptureInfos[i].name) });
        }
    }
    ma_context_uninit(&context);
    return result;
}

void AudioCapture::initMicrophone() {
    if (m_maDevice) {
        auto* oldDev = static_cast<ma_device*>(m_maDevice);
        ma_device_uninit(oldDev);
        delete oldDev;
        m_maDevice = nullptr;
    }
    if (m_maContext) {
        auto* oldCtx = static_cast<ma_context*>(m_maContext);
        ma_context_uninit(oldCtx);
        delete oldCtx;
        m_maContext = nullptr;
    }

    auto* ctx = new ma_context();
    if (ma_context_init(nullptr, 0, nullptr, ctx) != MA_SUCCESS) { delete ctx; return; }
    m_maContext = ctx;

    int selectedIdx = static_cast<int>(Mod::get()->getSettingValue<int64_t>("mic-device-index"));
    ma_device_id* pTargetDeviceID = nullptr;
    m_currentMicName = Localization::tr("win_default");

    ma_device_info* pCaptureInfos = nullptr;
    ma_uint32 captureCount = 0;
    if (selectedIdx >= 0 && ma_context_get_devices(ctx, nullptr, nullptr, &pCaptureInfos, &captureCount) == MA_SUCCESS) {
        if (static_cast<ma_uint32>(selectedIdx) < captureCount) {
            pTargetDeviceID = &pCaptureInfos[selectedIdx].id;
            m_currentMicName = pCaptureInfos[selectedIdx].name;
        }
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.pDeviceID = pTargetDeviceID;
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = 48000;
    config.dataCallback = micDataCallback;

    auto* device = new ma_device();
    if (ma_device_init(ctx, &config, device) != MA_SUCCESS) { delete device; return; }
    if (ma_device_start(device) != MA_SUCCESS) { ma_device_uninit(device); delete device; return; }
    m_maDevice = device;
}

void AudioCapture::restartMicrophone() { initMicrophone(); }

void AudioCapture::shutdown() {
    if (m_maDevice) {
        auto* device = static_cast<ma_device*>(m_maDevice);
        ma_device_uninit(device);
        delete device;
        m_maDevice = nullptr;
    }
    if (m_maContext) {
        auto* ctx = static_cast<ma_context*>(m_maContext);
        ma_context_uninit(ctx);
        delete ctx;
        m_maContext = nullptr;
    }
    m_initialized = false;
}
