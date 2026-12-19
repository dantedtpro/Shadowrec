#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/CCDirector.hpp>
#include "RecorderManager.hpp"
#include "VideoCapture.hpp"
#include "AudioCapture.hpp"
#include "WhitelistManager.hpp"
#include "ShadowRecPopup.hpp"
#include "KeybindUtils.hpp"
#include "Localization.hpp"
#include "SettingsCache.hpp"
#include <format>
#include <thread>
#include <atomic>

using namespace geode::prelude;

static bool isLevelEligibleByScope(GJGameLevel* level) {
    if (!Mod::get()->getSettingValue<bool>("enabled")) return false;
    auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
    if (scope == "Always in GD" || scope == "Any Level") return true;
    if (scope == "Whitelist Only") return WhitelistManager::isWhitelisted(level);
    return false;
}

class $modify(ShadowDirector, CCDirector) {
    void drawScene() {
        CCDirector::drawScene();
        auto& cfg = SettingsCache::get();
        if (!cfg.enabled.load(std::memory_order_relaxed) || cfg.isBindingHotkey.load(std::memory_order_relaxed)) return;

        // Throttle Win32 hotkey polling to ~60Hz (zero overhead at 240-360 FPS)
        static ULONGLONG lastPollMs = 0;
        ULONGLONG nowMs = GetTickCount64();
        if (nowMs - lastPollMs < 16) return;
        lastPollMs = nowMs;

        // Privacy/RAM: release the microphone after 30s without an active recording (reopened on next session)
        static ULONGLONG s_idleSinceMs = 0;
        if (!RecorderManager::get().isActive()) {
            if (s_idleSinceMs == 0) s_idleSinceMs = nowMs;
            else if (nowMs - s_idleSinceMs > 30000 && AudioCapture::get().isMicDeviceRunning()) {
                // ma_device_uninit can take 100+ ms: never do it on the render thread
                static std::atomic<bool> s_stopping{false};
                if (!s_stopping.exchange(true)) {
                    std::thread([]() {
                        AudioCapture::get().stopMicrophone(false);
                        s_stopping.store(false);
                    }).detach();
                }
            }
        } else {
            s_idleSinceMs = 0;
        }

        // Don't fire hotkeys while a GD text field has keyboard focus (level search, comments, etc.)
        auto* imeDisp = CCIMEDispatcher::sharedDispatcher();
        const bool typingInField = imeDisp && imeDisp->hasDelegate();

        // 1. Save Clip / Replay Combination
        static bool wasSavePressed = false;
        auto saveKb = cfg.getSaveKeybind();
        bool isSavePressed = !typingInField && KeybindUtils::isComboPressed(saveKb);
        if (isSavePressed && !wasSavePressed) {
            auto& rec = RecorderManager::get();
            if (rec.isActive()) {
                if (rec.isReplayBufferMode()) {
                    rec.saveReplayBuffer("Replay");
                } else {
                    rec.addChapterMarker("Manual Highlight");
                    Notification::create(
                        Localization::isSpanish()
                            ? "Marcador guardado (F10 para detener grabacion)"
                            : "Chapter marker added (F10 to stop recording)",
                        NotificationIcon::Info
                    )->show();
                }
            }
        }
        wasSavePressed = isSavePressed;

        // 2. Toggle Start / Stop Recording Combination
        static bool wasTogglePressed = false;
        auto toggleKb = cfg.getToggleKeybind();
        bool isTogglePressed = !typingInField && KeybindUtils::isComboPressed(toggleKb);
        if (isTogglePressed && !wasTogglePressed) {
            auto& rec = RecorderManager::get();
            if (rec.isActive()) {
                rec.stopSession(true, "Manual");
                Notification::create(Localization::tr("rec_stopped"), NotificationIcon::Info)->show();
            } else {
                auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                VideoCapture::get().reset();
                if (rec.startSession("GD_Manual", static_cast<int>(sz.width), static_cast<int>(sz.height))) {
                    Notification::create(Localization::tr("rec_started"), NotificationIcon::Success)->show();
                }
            }
        }
        wasTogglePressed = isTogglePressed;
    }
};

class $modify(ShadowEGLView, CCEGLView) {
    void swapBuffers() {
        VideoCapture::get().onSwapBuffers();
        CCEGLView::swapBuffers();
    }
};

class $modify(ShadowMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        log::info("ShadowRec: MenuLayer::init safe entry reached");
        SettingsCache::get().initListeners();
        static bool s_checkedRecovery = false;
        if (!s_checkedRecovery) {
            s_checkedRecovery = true;
            RecorderManager::get().recoverOrphanedRecordings();
            RecorderManager::get().probeHardwareEncoderAsync();

            geode::listenForSettingChanges<bool>("enabled", [](bool isEnabled) {
                if (!isEnabled) {
                    if (RecorderManager::get().isActive()) {
                        RecorderManager::get().stopSession(false);
                    }
                    AudioCapture::get().shutdown();
                }
            });

            auto mod = Mod::get();
            if (mod->getSettingValue<bool>("enabled") && !RecorderManager::get().isActive()) {
                bool autoReplay = mod->getSettingValue<bool>("auto-replay-on-launch");
                bool alwaysInGD = (mod->getSettingValue<std::string>("record-scope") == "Always in GD");
                if (autoReplay || alwaysInGD) {
                    if (autoReplay && !mod->getSettingValue<bool>("replay-buffer-mode")) {
                        mod->setSettingValue<bool>("replay-buffer-mode", true);
                    }
                    auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                    VideoCapture::get().reset();
                    RecorderManager::get().startSession(
                        alwaysInGD ? "GD_Always" : "GD_Replay",
                        static_cast<int>(sz.width),
                        static_cast<int>(sz.height)
                    );
                }
            }
        }

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            CCNode* btnSpr = CCSprite::create("shadowrec_btn.png"_spr);
            if (btnSpr) {
                btnSpr->setScale(44.f / std::max(btnSpr->getContentSize().width, 1.f));
            } else {
                btnSpr = CircleButtonSprite::createWithSpriteFrameName("GJ_playBtn2_001.png", 1.f, CircleBaseColor::Pink, CircleBaseSize::MediumAlt);
            }
            if (btnSpr) {
                auto btn = CCMenuItemSpriteExtra::create(btnSpr, this, menu_selector(ShadowMenuLayer::onOpenShadowRec));
                if (btn) {
                    btn->setID("shadowrec-menu-btn"_spr);
                    bottomMenu->addChild(btn);
                    bottomMenu->updateLayout();
                }
            }
        }
        return true;
    }
    void onOpenShadowRec(CCObject*) {
        if (auto popup = ShadowRecPopup::create()) {
            popup->show();
        }
    }
};

class $modify(ShadowLevelInfoLayer, LevelInfoLayer) {
    struct Fields { CCMenuItemSpriteExtra* m_wlBtn = nullptr; };

    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (auto leftMenu = this->getChildByID("left-side-menu")) {
            bool active = WhitelistManager::isWhitelisted(level);
            auto spr = ButtonSprite::create(active ? "REC: ON" : "REC: OFF", "bigFont.fnt", active ? "GJ_button_01.png" : "GJ_button_04.png", 0.5f);
            spr->setScale(0.55f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ShadowLevelInfoLayer::onToggleWhitelist));
            btn->setID("whitelist-toggle-btn"_spr);
            m_fields->m_wlBtn = btn;
            leftMenu->addChild(btn);
            leftMenu->updateLayout();
        }
        return true;
    }

    void onToggleWhitelist(CCObject*) {
        bool nowInList = WhitelistManager::toggleLevel(m_level);
        if (m_fields->m_wlBtn) {
            auto spr = ButtonSprite::create(nowInList ? "REC: ON" : "REC: OFF", "bigFont.fnt", nowInList ? "GJ_button_01.png" : "GJ_button_04.png", 0.5f);
            spr->setScale(0.55f);
            m_fields->m_wlBtn->setNormalImage(spr);
        }
        Notification::create(
            Localization::tr(nowInList ? "wl_added" : "wl_removed"),
            nowInList ? NotificationIcon::Success : NotificationIcon::Info
        )->show();
    }
};

class $modify(ShadowPlayLayer, PlayLayer) {
    struct Fields {
        int m_bestBeforeAttempt = 0;
        int m_attemptStartPct = 0;
        bool m_startedByLevelEntry = false;
        bool m_pendingCompleteSave = false;
        bool m_pendingCompleteReplay = false;
        std::string m_pendingCompleteTag;
    };

    bool flushPendingCompleteSave() {
        if (!m_fields->m_pendingCompleteSave) return false;
        this->stopActionByTag(774422);
        m_fields->m_pendingCompleteSave = false;
        std::string tag = m_fields->m_pendingCompleteTag;
        bool isRep = m_fields->m_pendingCompleteReplay;
        if (!RecorderManager::get().isActive()) return false;
        if (isRep) {
            RecorderManager::get().saveReplayBuffer(tag, true, RecorderManager::get().attemptStart());
            return true;
        } else if (m_fields->m_startedByLevelEntry) {
            RecorderManager::get().stopSession(true, tag);
            m_fields->m_startedByLevelEntry = false;
            Notification::create(
                Localization::isSpanish()
                    ? "Grabacion finalizada tras completar el nivel (reentra o pulsa F10 para grabar de nuevo)"
                    : "Recording stopped after level completion (re-enter or press F10 to record again)",
                NotificationIcon::Info
            )->show();
            return true;
        }
        return false;
    }

    void onDelayedLevelCompleteSave() {
        flushPendingCompleteSave();
    }

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects) || !level) return false;
        log::info("ShadowRec: PlayLayer::init reached");
        SettingsCache::get().initListeners();
        RecorderManager::get().markAttemptStart();
        m_fields->m_bestBeforeAttempt = level->m_normalPercent;
        m_fields->m_attemptStartPct = this->getCurrentPercentInt();

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool autoEnter = Mod::get()->getSettingValue<bool>("auto-record-on-enter");

        // Only start a new level recording if none is currently active and auto-record-on-enter is enabled
        if (scope != "Always in GD" && autoEnter && !RecorderManager::get().isActive()) {
            if (isLevelEligibleByScope(level)) {
                auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                VideoCapture::get().reset();
                if (RecorderManager::get().startSession(level->m_levelName, static_cast<int>(sz.width), static_cast<int>(sz.height))) {
                    m_fields->m_startedByLevelEntry = true;
                }
            }
        }


        return true;
    }

    void resetLevel() {
        bool completionJustSaved = flushPendingCompleteSave();
        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool isReplay = RecorderManager::get().isReplayBufferMode();
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");

        // Auto-save New Best / All Attempts on death (works for BOTH Replay Buffer and Direct Recording!)
        // Skip when this same reset already flushed a pending level-completion save to avoid duplicate clips.
        if (!completionJustSaved && RecorderManager::get().isActive() && (!m_isPracticeMode || allowPractice)) {
            int currentPct = this->getCurrentPercentInt();
            int minPct = static_cast<int>(Mod::get()->getSettingValue<int64_t>("min-percent-save"));
            auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");

            bool isNewBest = !m_isPracticeMode && (currentPct > m_fields->m_bestBeforeAttempt);
            if (isNewBest) m_fields->m_bestBeforeAttempt = currentPct;

            bool shouldKeep = false;
            if (saveMode == "All Attempts" && currentPct >= minPct) shouldKeep = true;
            else if (saveMode == "100% or New Best" && isNewBest && currentPct >= minPct) shouldKeep = true;

            int attNum = std::max(1, static_cast<int>(m_attempts));
            std::string runPct = (m_fields->m_attemptStartPct > 0)
                ? std::format("{}-{}%", m_fields->m_attemptStartPct, currentPct)
                : std::format("{}%", currentPct);
            std::string smartTag = isNewBest
                ? std::format("PB_{}_Att{}", runPct, attNum)
                : std::format("{}_Att{}", runPct, attNum);

            if (!isReplay && (isNewBest || currentPct >= minPct)) {
                RecorderManager::get().addChapterMarker(
                    isNewBest ? std::format("New Best {} (Att {})", runPct, attNum)
                              : std::format("Death {} (Att {})", runPct, attNum)
                );
            }

            if (isReplay) {
                if (shouldKeep) {
                    RecorderManager::get().saveReplayBuffer(smartTag, true, RecorderManager::get().attemptStart());
                }
            }
            // Direct mode: one continuous recording per level entry. Deaths only add chapter markers
            // (above) - FFmpeg is never stopped/restarted on death, so there is no recording hitch and
            // the whole run up to the completion/exit stays in a single file.
        }
        if (scope != "Always in GD" && m_fields->m_startedByLevelEntry && m_isPracticeMode && !allowPractice) {
            // Practice Mode is excluded from automatic level recording unless "Record Practice" is ON.
            RecorderManager::get().stopSession(false);
            m_fields->m_startedByLevelEntry = false;
        }

        PlayLayer::resetLevel();
        RecorderManager::get().markAttemptStart();
        m_fields->m_attemptStartPct = this->getCurrentPercentInt();
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (!RecorderManager::get().isActive()) return;
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");
        if (m_isPracticeMode && !allowPractice) {
            auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
            if (scope != "Always in GD" && m_fields->m_startedByLevelEntry) {
                RecorderManager::get().stopSession(false);
                m_fields->m_startedByLevelEntry = false;
            }
            return;
        }

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");
        if (saveMode == "Manual / Replay Buffer Only") return;

        int attNum = std::max(1, static_cast<int>(m_attempts));
        std::string compTag = (m_fields->m_attemptStartPct > 0)
            ? std::format("{}-100%_Att{}", m_fields->m_attemptStartPct, attNum)
            : std::format("100%_Att{}", attNum);

        if (!RecorderManager::get().isReplayBufferMode()) {
            RecorderManager::get().addChapterMarker(std::format("Complete {} (Att {})", compTag, attNum));
        }

        // C2: Delay completion save (setting end-screen-seconds) so the full end-screen & final frames are always captured!
        bool isRep = RecorderManager::get().isReplayBufferMode();
        if (isRep || (scope != "Always in GD" && m_fields->m_startedByLevelEntry)) {
            m_fields->m_pendingCompleteSave = true;
            m_fields->m_pendingCompleteReplay = isRep;
            m_fields->m_pendingCompleteTag = compTag;
            this->stopActionByTag(774422);
            auto seq = CCSequence::create(
                CCDelayTime::create(static_cast<float>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("end-screen-seconds"), 3, 30))),
                CCCallFunc::create(this, callfunc_selector(ShadowPlayLayer::onDelayedLevelCompleteSave)),
                nullptr
            );
            seq->setTag(774422);
            this->runAction(seq);
        }
    }

    void onQuit() {
        bool completionJustSaved = flushPendingCompleteSave();
        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool saveOnExit = Mod::get()->getSettingValue<bool>("save-on-exit");
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");

        if (scope != "Always in GD" && RecorderManager::get().isActive() && m_fields->m_startedByLevelEntry) {
            bool discardPractice = m_isPracticeMode && !allowPractice;
            RecorderManager::get().stopSession(saveOnExit && !discardPractice && !completionJustSaved, "Exit");
            m_fields->m_startedByLevelEntry = false;
        }
        PlayLayer::onQuit();
    }


};

class $modify(ShadowPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto rightMenu = this->getChildByID("right-side-menu");
        if (!rightMenu) return;
        auto spr = ButtonSprite::create("REC", "bigFont.fnt", "GJ_button_06.png", 0.55f);
        spr->setScale(0.65f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ShadowPauseLayer::onOpenShadowRec));
        btn->setID("shadowrec-panel-btn"_spr);
        rightMenu->addChild(btn);
        rightMenu->updateLayout();
    }
    void onOpenShadowRec(CCObject*) { if (auto popup = ShadowRecPopup::create()) popup->show(); }
};
