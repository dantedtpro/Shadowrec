#pragma once
#include <Geode/Geode.hpp>
#include <atomic>
#include <cstdint>
#include "KeybindUtils.hpp"

class SettingsCache {
public:
    static SettingsCache& get() {
        static SettingsCache instance;
        return instance;
    }

    static uint32_t packKeybind(ParsedKeybind const& kb) {
        uint32_t packed = static_cast<uint32_t>(kb.mainVk & 0xFFFF);
        if (kb.ctrl)  packed |= (1u << 16);
        if (kb.shift) packed |= (1u << 17);
        if (kb.alt)   packed |= (1u << 18);
        return packed;
    }

    static ParsedKeybind unpackKeybind(uint32_t packed) {
        ParsedKeybind kb;
        kb.mainVk = static_cast<int>(packed & 0xFFFF);
        kb.ctrl   = (packed & (1u << 16)) != 0;
        kb.shift  = (packed & (1u << 17)) != 0;
        kb.alt    = (packed & (1u << 18)) != 0;
        return kb;
    }

    void refreshAll() {
        auto m = geode::Mod::get();
        enabled.store(m->getSettingValue<bool>("enabled"), std::memory_order_relaxed);
        pauseWhenMinimized.store(m->getSettingValue<bool>("pause-when-minimized"), std::memory_order_relaxed);
        recordMic.store(m->getSettingValue<bool>("record-mic"), std::memory_order_relaxed);
        gameVolume.store(static_cast<float>(m->getSettingValue<double>("game-volume")), std::memory_order_relaxed);
        micVolume.store(static_cast<float>(m->getSettingValue<double>("mic-volume")), std::memory_order_relaxed);
        micNoiseGate.store(static_cast<float>(m->getSettingValue<double>("mic-noise-gate")), std::memory_order_relaxed);
        extraVolume[0].store(static_cast<float>(m->getSettingValue<double>("extra1-volume")), std::memory_order_relaxed);
        extraVolume[1].store(static_cast<float>(m->getSettingValue<double>("extra2-volume")), std::memory_order_relaxed);
        extraVolume[2].store(static_cast<float>(m->getSettingValue<double>("extra3-volume")), std::memory_order_relaxed);
        replaySeconds.store(static_cast<int>(m->getSettingValue<int64_t>("replay-seconds")), std::memory_order_relaxed);
        micSyncOffsetMs.store(static_cast<int>(m->getSettingValue<int64_t>("mic-sync-offset-ms")), std::memory_order_relaxed);

        m_saveKbPacked.store(packKeybind(KeybindUtils::parseCombo(m->getSettingValue<std::string>("save-hotkey-combo"))), std::memory_order_relaxed);
        m_toggleKbPacked.store(packKeybind(KeybindUtils::parseCombo(m->getSettingValue<std::string>("toggle-rec-hotkey-combo"))), std::memory_order_relaxed);
    }

    void initListeners() {
        if (m_initialized.exchange(true)) return;
        refreshAll();

        geode::listenForSettingChanges<bool>("enabled", [this](bool v) { enabled.store(v, std::memory_order_relaxed); });
        geode::listenForSettingChanges<bool>("pause-when-minimized", [this](bool v) { pauseWhenMinimized.store(v, std::memory_order_relaxed); });
        geode::listenForSettingChanges<bool>("record-mic", [this](bool v) { recordMic.store(v, std::memory_order_relaxed); });
        geode::listenForSettingChanges<double>("game-volume", [this](double v) { gameVolume.store(static_cast<float>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<double>("mic-volume", [this](double v) { micVolume.store(static_cast<float>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<double>("mic-noise-gate", [this](double v) { micNoiseGate.store(static_cast<float>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<double>("extra1-volume", [this](double v) { extraVolume[0].store(static_cast<float>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<double>("extra2-volume", [this](double v) { extraVolume[1].store(static_cast<float>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<double>("extra3-volume", [this](double v) { extraVolume[2].store(static_cast<float>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<int64_t>("replay-seconds", [this](int64_t v) { replaySeconds.store(static_cast<int>(v), std::memory_order_relaxed); });
        geode::listenForSettingChanges<int64_t>("mic-sync-offset-ms", [this](int64_t v) { micSyncOffsetMs.store(static_cast<int>(v), std::memory_order_relaxed); });

        geode::listenForSettingChanges<std::string>("save-hotkey-combo", [this](std::string v) {
            m_saveKbPacked.store(packKeybind(KeybindUtils::parseCombo(v)), std::memory_order_relaxed);
        });
        geode::listenForSettingChanges<std::string>("toggle-rec-hotkey-combo", [this](std::string v) {
            m_toggleKbPacked.store(packKeybind(KeybindUtils::parseCombo(v)), std::memory_order_relaxed);
        });
    }

    ParsedKeybind getSaveKeybind() const {
        return unpackKeybind(m_saveKbPacked.load(std::memory_order_relaxed));
    }

    ParsedKeybind getToggleKeybind() const {
        return unpackKeybind(m_toggleKbPacked.load(std::memory_order_relaxed));
    }

    std::atomic<bool> enabled{true};
    std::atomic<bool> pauseWhenMinimized{true};
    std::atomic<bool> recordMic{true};
    std::atomic<float> gameVolume{1.0f};
    std::atomic<float> micVolume{1.0f};
    std::atomic<float> micNoiseGate{0.01f};
    std::atomic<float> extraVolume[3]{{1.0f}, {1.0f}, {1.0f}};
    std::atomic<int> replaySeconds{45};
    std::atomic<int> micSyncOffsetMs{0};
    std::atomic<bool> isBindingHotkey{false};

private:
    SettingsCache() = default;
    std::atomic<bool> m_initialized{false};
    std::atomic<uint32_t> m_saveKbPacked{0};
    std::atomic<uint32_t> m_toggleKbPacked{0};
};
