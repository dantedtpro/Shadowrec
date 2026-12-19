#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_DECODING
#include "miniaudio.h"

#include "AudioCapture.hpp"
#include "RecorderManager.hpp"
#include "Localization.hpp"
#include "SettingsCache.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <thread>

using namespace geode::prelude;

static std::atomic<float> s_micPeakShared{0.0f};
static std::atomic<float> s_gamePeakShared{0.0f};
static std::atomic<bool> s_micOutageCounted{false};

float AudioCapture::getMicPeakLevel() const { return s_micPeakShared.load(); }
float AudioCapture::getGamePeakLevel() const { return s_gamePeakShared.load(); }

static FMOD_RESULT F_CALLBACK fmodCaptureCallback(
    FMOD_DSP_STATE*, float* inbuffer, float* outbuffer,
    unsigned int length, int inchannels, int* outchannels
) {
    size_t totalSamples = static_cast<size_t>(length) * inchannels;
    std::memcpy(outbuffer, inbuffer, totalSamples * sizeof(float));
    if (outchannels) *outchannels = inchannels;
    if (inchannels < 1) return FMOD_OK;

    auto& cfg = SettingsCache::get();
    float gameVol = cfg.gameVolume.load(std::memory_order_relaxed);
    float maxPeak = 0.0f;

    auto& rec = RecorderManager::get();
    if (rec.isActive()) {
        thread_local std::vector<float> stereo;
        stereo.resize(static_cast<size_t>(length) * 2);
        for (unsigned int i = 0; i < length; ++i) {
            float l = std::clamp(inbuffer[i * inchannels] * gameVol, -1.0f, 1.0f);
            float r = inchannels > 1 ? std::clamp(inbuffer[i * inchannels + 1] * gameVol, -1.0f, 1.0f) : l;
            stereo[i * 2] = l;
            stereo[i * 2 + 1] = r;
            maxPeak = std::max(maxPeak, std::max(std::abs(l), std::abs(r)));
        }
        rec.pushGameAudio(stereo.data(), stereo.size());

        bool wantMic = cfg.recordMic.load(std::memory_order_relaxed);
        bool micHealthy = AudioCapture::get().isMicHealthy();
        if (micHealthy) s_micOutageCounted.store(false, std::memory_order_relaxed);
        if (!wantMic || !micHealthy) {
            if (wantMic && !micHealthy && rec.hasFirstVideoFrameSent()) {
                if (!s_micOutageCounted.exchange(true, std::memory_order_relaxed)) rec.recordAudioDrop();
            }
        }
    } else {
        for (unsigned int i = 0; i < length; ++i) {
            maxPeak = std::max(maxPeak, std::abs(inbuffer[i * inchannels] * gameVol));
        }
    }

    s_gamePeakShared.store(std::min(1.0f, maxPeak));
    return FMOD_OK;
}

static void micNotificationCallback(const ma_device_notification* pNotification) {
    if (!pNotification) return;
    if (pNotification->type == ma_device_notification_type_stopped) {
        AudioCapture::get().markMicStopped();
    }
}

static void micDataCallback(ma_device*, void*, const void* pInput, ma_uint32 frameCount) {
    if (!pInput) return;
    AudioCapture::get().markMicDataReceived();

    auto& cfg = SettingsCache::get();
    float micVol = cfg.micVolume.load(std::memory_order_relaxed);
    float gateThreshold = cfg.micNoiseGate.load(std::memory_order_relaxed);
    const float* in = static_cast<const float*>(pInput);

    float blockPeak = 0.0f;
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        blockPeak = std::max(blockPeak, std::abs(in[i]));
    }

    bool micEnabled = cfg.recordMic.load(std::memory_order_relaxed);

    // Smooth smooth Noise Gate: 250ms hold + gentle release fade (zero clicks or chopped word endings)
    thread_local int holdFramesLeft = 0;
    thread_local float gateGain = 0.0f;
    constexpr int kHoldFrames = 12000; // 250 ms @ 48 kHz
    constexpr float kAttackStep = 1.0f / 240.0f;  // ~5 ms attack
    constexpr float kReleaseStep = 1.0f / 4800.0f; // ~100 ms release

    bool aboveThreshold = micEnabled && (gateThreshold <= 0.0001f || blockPeak >= gateThreshold);
    if (aboveThreshold) {
        holdFramesLeft = kHoldFrames;
    } else if (holdFramesLeft > 0) {
        holdFramesLeft = std::max(0, holdFramesLeft - static_cast<int>(frameCount));
    }

    bool gateActive = micEnabled && (aboveThreshold || holdFramesLeft > 0);
    s_micPeakShared.store((gateActive || gateGain > 0.01f) ? std::min(1.0f, blockPeak * micVol) : 0.0f);

    auto& rec = RecorderManager::get();
    if (!rec.isActive() || !micEnabled) return;

    // Duplicate mono mic into stereo (matches FFmpeg -ac 2) using zero-allocation thread_local buffer
    thread_local std::vector<float> processed;
    processed.resize(static_cast<size_t>(frameCount) * 2);
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        if (gateActive) {
            gateGain = std::min(1.0f, gateGain + kAttackStep);
        } else {
            gateGain = std::max(0.0f, gateGain - kReleaseStep);
        }
        float s = 0.0f;
        if (gateGain > 0.0001f) {
            float boosted = in[i] * micVol * gateGain;
            // C1-continuous soft-limiter above 0.85 (no step discontinuity at threshold)
            float absB = std::abs(boosted);
            if (absB > 0.85f) {
                float sign = (boosted >= 0.0f) ? 1.0f : -1.0f;
                s = sign * (0.85f + 0.15f * std::tanh((absB - 0.85f) / 0.15f));
            } else {
                s = boosted;
            }
        }
        processed[i * 2] = s;
        processed[i * 2 + 1] = s;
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
    m_initialized = true;
}

std::string AudioCapture::getCurrentMicName() const {
    std::lock_guard<std::mutex> lk(m_micNameMutex);
    return m_currentMicName;
}

// Serializes all microphone open/reopen operations on one background worker: the render thread
// never waits on WASAPI/miniaudio device init (100-500 ms each).
void AudioCapture::enqueueMicInit() {
    {
        std::lock_guard<std::mutex> lk(m_micReqMutex);
        m_micPending = true;
        if (m_micWorkerRunning) return;
        m_micWorkerRunning = true;
    }
    std::thread([this]() {
        while (true) {
            {
                std::lock_guard<std::mutex> lk(m_micReqMutex);
                if (!m_micPending) {
                    m_micWorkerRunning = false;
                    return;
                }
                m_micPending = false;
            }
            int idx = static_cast<int>(Mod::get()->getSettingValue<int64_t>("mic-device-index"));
            std::string defName = Localization::tr("win_default");
            {
                std::lock_guard<std::mutex> lk(m_micMutex);
                if (m_micWanted.load(std::memory_order_relaxed)) initMicrophone(idx, defName);
            }
        }
    }).detach();
}

void AudioCapture::ensureMicrophoneReady() {
    m_micWanted.store(true, std::memory_order_relaxed);
    // If it is already running and not being released, keep it; a fresh request only matters
    // while the idle timer is stopping it or after it was released.
    if (m_micRunning.load(std::memory_order_relaxed) && !m_micStopping.load(std::memory_order_acquire)) return;
    enqueueMicInit();
}

void AudioCapture::initFMODTap() {
    if (m_dspPtr) return;
    auto engine = FMODAudioEngine::sharedEngine();
    if (!engine || !engine->m_system) return;

    int sampleRate = 48000;
    if (engine->m_system->getSoftwareFormat(&sampleRate, nullptr, nullptr) == FMOD_OK && sampleRate > 0) {
        m_gameSampleRate = sampleRate;
    }

    FMOD_DSP_DESCRIPTION dspDesc{};
    std::memcpy(dspDesc.name, "ShadowRecTap", sizeof("ShadowRecTap"));
    dspDesc.version = 0x00010000;
    dspDesc.numinputbuffers = 1;
    dspDesc.numoutputbuffers = 1;
    dspDesc.read = fmodCaptureCallback;

    FMOD::DSP* dsp = nullptr;
    if (engine->m_system->createDSP(&dspDesc, &dsp) == FMOD_OK && dsp) {
        FMOD::ChannelGroup* masterGroup = nullptr;
        if (engine->m_system->getMasterChannelGroup(&masterGroup) == FMOD_OK && masterGroup) {
            if (masterGroup->addDSP(FMOD_CHANNELCONTROL_DSP_TAIL, dsp) == FMOD_OK) {
                m_dspPtr = dsp;
            } else {
                dsp->release();
            }
        }
    }
}

static std::vector<AudioDeviceInfo> enumerateMicrophonesUncached() {
    std::vector<AudioDeviceInfo> result;
    result.push_back({ -1, Localization::tr("win_default") });

    ma_context context{};
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) return result;

    ma_device_info* pCaptureInfos = nullptr;
    ma_uint32 captureCount = 0;
    if (ma_context_get_devices(&context, nullptr, nullptr, &pCaptureInfos, &captureCount) == MA_SUCCESS && pCaptureInfos && captureCount > 0) {
        for (ma_uint32 i = 0; i < captureCount; ++i) {
            std::string devName(pCaptureInfos[i].name);
            if (!devName.empty()) {
                result.push_back({ static_cast<int>(i), devName });
            }
        }
    }
    ma_context_uninit(&context);
    return result;
}

std::vector<AudioDeviceInfo> AudioCapture::getAvailableMicrophones() {
    // Enumerating builds a ma_context (50-300 ms), so the UI gets the cached list instantly and
    // an older-than-5s cache is refreshed in the background (stale-while-revalidate).
    uint64_t nowMs = GetTickCount64();
    uint64_t cachedMs = m_micCacheMs.load(std::memory_order_acquire);
    std::vector<AudioDeviceInfo> out;
    {
        std::lock_guard<std::mutex> lk(m_micListMutex);
        out = m_cachedMics;
    }
    if (out.empty()) out.push_back({ -1, Localization::tr("win_default") });
    if (cachedMs == 0 || nowMs - cachedMs >= 5000) {
        if (!m_micListRefreshing.exchange(true, std::memory_order_acq_rel)) {
            std::thread([this]() {
                auto fresh = enumerateMicrophonesUncached();
                {
                    std::lock_guard<std::mutex> lk(m_micListMutex);
                    m_cachedMics = std::move(fresh);
                }
                m_micCacheMs.store(GetTickCount64(), std::memory_order_release);
                m_micListRefreshing.store(false, std::memory_order_release);
            }).detach();
        }
    }
    return out;
}

void AudioCapture::initMicrophone(int selectedIdx, std::string defName) {
    m_micRunning.store(false, std::memory_order_relaxed);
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

    ma_device_id* pTargetDeviceID = nullptr;
    {
        std::lock_guard<std::mutex> lk(m_micNameMutex);
        m_currentMicName = defName;
    }

    ma_device_info* pCaptureInfos = nullptr;
    ma_uint32 captureCount = 0;
    if (selectedIdx >= 0 && ma_context_get_devices(ctx, nullptr, nullptr, &pCaptureInfos, &captureCount) == MA_SUCCESS) {
        if (static_cast<ma_uint32>(selectedIdx) < captureCount) {
            pTargetDeviceID = &pCaptureInfos[selectedIdx].id;
            std::lock_guard<std::mutex> lk(m_micNameMutex);
            m_currentMicName = pCaptureInfos[selectedIdx].name;
        }
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.pDeviceID = pTargetDeviceID;
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = 48000;
    config.periodSizeInMilliseconds = 10;
    config.dataCallback = micDataCallback;
    config.notificationCallback = micNotificationCallback;

    auto* device = new ma_device();
    if (ma_device_init(ctx, &config, device) != MA_SUCCESS) { delete device; return; }
    if (ma_device_start(device) != MA_SUCCESS) { ma_device_uninit(device); delete device; return; }
    m_maDevice = device;
    m_lastMicDataMs.store(GetTickCount64(), std::memory_order_relaxed);
    m_micRunning.store(true, std::memory_order_relaxed);
}

void AudioCapture::restartMicrophone() {
    // Prev/Next mic runs on the render thread: hand the device reopen (up to ~500 ms) to the worker.
    m_micWanted.store(true, std::memory_order_relaxed);
    enqueueMicInit();
}

void AudioCapture::stopMicrophone(bool force) {
    {
        std::lock_guard<std::mutex> lk(m_micReqMutex);
        if (!force && m_micWanted.load(std::memory_order_relaxed)) return;
        m_micWanted.store(false, std::memory_order_relaxed);
        m_micPending = false;
        m_micStopping.store(true, std::memory_order_release);
    }
    {
        std::lock_guard<std::mutex> lk(m_micMutex);
        m_micRunning.store(false, std::memory_order_relaxed);
        s_micPeakShared.store(0.0f);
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
    }
    m_micStopping.store(false, std::memory_order_release);
}

void AudioCapture::shutdown() {
    stopMicrophone();
    if (m_dspPtr) {
        auto engine = FMODAudioEngine::sharedEngine();
        if (engine && engine->m_system) {
            FMOD::ChannelGroup* masterGroup = nullptr;
            if (engine->m_system->getMasterChannelGroup(&masterGroup) == FMOD_OK && masterGroup) {
                masterGroup->removeDSP(static_cast<FMOD::DSP*>(m_dspPtr));
            }
        }
        static_cast<FMOD::DSP*>(m_dspPtr)->release();
        m_dspPtr = nullptr;
    }
    m_initialized = false;
}

void AudioCapture::markMicDataReceived() {
    m_lastMicDataMs.store(GetTickCount64(), std::memory_order_relaxed);
    if (!m_micRunning.load(std::memory_order_relaxed)) {
        m_micRunning.store(true, std::memory_order_relaxed);
    }
}

void AudioCapture::markMicStopped() {
    m_micRunning.store(false, std::memory_order_relaxed);
}

bool AudioCapture::isMicHealthy() const {
    if (!m_micRunning.load(std::memory_order_relaxed)) return false;
    uint64_t lastMs = m_lastMicDataMs.load(std::memory_order_relaxed);
    uint64_t nowMs = GetTickCount64();
    // If mic stops sending callbacks for >300ms (unplugged/sleep), treat as unhealthy so FMOD injects silence
    return (nowMs >= lastMs) && ((nowMs - lastMs) < 300);
}
