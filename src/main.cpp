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

        // 1. Save Clip / Replay Combination
        static bool wasSavePressed = false;
        auto saveKb = cfg.getSaveKeybind();
        bool isSavePressed = KeybindUtils::isComboPressed(saveKb);
        if (isSavePressed && !wasSavePressed) {
            auto& rec = RecorderManager::get();
            if (rec.isActive()) {
                if (rec.isReplayBufferMode()) {
                    rec.saveReplayBuffer("Replay");
                } else {
                    rec.stopSession(true, "Clip");
                    auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                    VideoCapture::get().reset();
                    rec.startSession("GD_Capture", static_cast<int>(sz.width), static_cast<int>(sz.height));
                }
            }
        }
        wasSavePressed = isSavePressed;

        // 2. Toggle Start / Stop Recording Combination
        static bool wasTogglePressed = false;
        auto toggleKb = cfg.getToggleKeybind();
        bool isTogglePressed = KeybindUtils::isComboPressed(toggleKb);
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
        log::info("ShadowRec: MenuLayer::init reached safely");
        SettingsCache::get().initListeners();

        // Defer FMOD, mic, and GPU probe by 0.25s so MenuLayer finishes rendering first
        this->runAction(CCSequence::create(
            CCDelayTime::create(0.25f),
            CCCallFunc::create(this, callfunc_selector(ShadowMenuLayer::deferredInit)),
            nullptr
        ));

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            auto spr = CircleButtonSprite::createWithSpriteFrameName("GJ_playBtn2_001.png", 1.f, CircleBaseColor::Pink, CircleBaseSize::MediumAlt);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ShadowMenuLayer::onOpenShadowRec));
            btn->setID("shadowrec-menu-btn"_spr);
            bottomMenu->addChild(btn);
            bottomMenu->updateLayout();
        }
        return true;
    }

    void deferredInit() {
        log::info("ShadowRec: running deferredInit");
        AudioCapture::get().init();
        if (Mod::get()->getSettingValue<bool>("record-mic")) {
            AudioCapture::get().ensureMicrophoneReady();
        }
        RecorderManager::get().probeHardwareEncoderAsync();

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool autoLaunchReplay = Mod::get()->getSettingValue<bool>("auto-replay-on-launch");
        if (Mod::get()->getSettingValue<bool>("enabled") && (autoLaunchReplay || scope == "Always in GD") && !RecorderManager::get().isActive()) {
            if (autoLaunchReplay) Mod::get()->setSettingValue<bool>("replay-buffer-mode", true);
            if (auto view = CCEGLView::sharedOpenGLView()) {
                auto sz = view->getFrameSize();
                VideoCapture::get().reset();
                RecorderManager::get().startSession(autoLaunchReplay ? "GD_Replay" : "GD_FullSession", static_cast<int>(sz.width), static_cast<int>(sz.height));
            }
        }
    }
    void onOpenShadowRec(CCObject*) { ShadowRecPopup::create()->show(); }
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
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        log::info("ShadowRec: PlayLayer::init reached");
        SettingsCache::get().initListeners();
        AudioCapture::get().init();
        if (Mod::get()->getSettingValue<bool>("record-mic")) {
            AudioCapture::get().ensureMicrophoneReady();
        }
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

        if (Mod::get()->getSettingValue<bool>("show-indicator") && RecorderManager::get().isActive()) {
            bool isRep = RecorderManager::get().isReplayBufferMode();
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            auto holder = CCNode::create();
            holder->setID("rec-indicator"_spr);
            holder->setPosition({ 10.f, winSize.height - 12.f });

            auto dot = CCLayerColor::create(isRep ? ccColor4B{ 80, 210, 255, 220 } : ccColor4B{ 255, 55, 55, 220 }, 6.f, 6.f);
            dot->setPosition({ 0.f, -3.f });
            dot->runAction(CCRepeatForever::create(CCSequence::create(
                CCFadeTo::create(0.6f, 90),
                CCFadeTo::create(0.6f, 230),
                nullptr
            )));
            holder->addChild(dot);

            auto badge = CCLabelBMFont::create(isRep ? "REPLAY" : "REC", "bigFont.fnt");
            badge->setScale(0.32f);
            badge->setColor(isRep ? ccColor3B{ 130, 225, 255 } : ccColor3B{ 255, 80, 80 });
            badge->setOpacity(210);
            badge->setAnchorPoint({ 0.f, 0.5f });
            badge->setPosition({ 10.f, 0.f });
            holder->addChild(badge);
            this->addChild(holder, 999);
        }
        return true;
    }

    void resetLevel() {
        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool isReplay = RecorderManager::get().isReplayBufferMode();
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");
        bool saveOnExit = Mod::get()->getSettingValue<bool>("save-on-exit");

        // Auto-save New Best / All Attempts on death (works for BOTH Replay Buffer and Direct Recording!)
        if (RecorderManager::get().isActive() && (!m_isPracticeMode || allowPractice)) {
            int currentPct = this->getCurrentPercentInt();
            int minPct = static_cast<int>(Mod::get()->getSettingValue<int64_t>("min-percent-save"));
            auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");

            bool isNewBest = !m_isPracticeMode && (currentPct > m_fields->m_bestBeforeAttempt);
            if (isNewBest) m_fields->m_bestBeforeAttempt = currentPct;

            bool shouldKeep = false;
            if (saveMode == "All Attempts" && currentPct >= minPct) shouldKeep = true;
            else if (saveMode == "100% or New Best" && isNewBest && currentPct >= minPct) shouldKeep = true;

            if (isReplay) {
                if (shouldKeep) {
                    std::string tag = (m_fields->m_attemptStartPct > 0)
                        ? std::format("{}-{}%", m_fields->m_attemptStartPct, currentPct)
                        : std::format("{}%", currentPct);
                    RecorderManager::get().saveReplayBuffer(tag);
                }
            } else if (scope != "Always in GD" && !saveOnExit && m_fields->m_startedByLevelEntry) {
                RecorderManager::get().stopSession(shouldKeep, std::to_string(currentPct) + "%");
                m_fields->m_startedByLevelEntry = false;
            }
        } else if (scope != "Always in GD" && !isReplay && !saveOnExit && m_fields->m_startedByLevelEntry) {
            RecorderManager::get().stopSession(false);
            m_fields->m_startedByLevelEntry = false;
        }

        PlayLayer::resetLevel();
        m_fields->m_attemptStartPct = this->getCurrentPercentInt();

        bool autoEnter = Mod::get()->getSettingValue<bool>("auto-record-on-enter");
        if (scope != "Always in GD" && !isReplay && !saveOnExit && autoEnter && !RecorderManager::get().isActive()) {
            if ((!m_isPracticeMode || allowPractice) && isLevelEligibleByScope(m_level)) {
                auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                VideoCapture::get().reset();
                if (RecorderManager::get().startSession(m_level->m_levelName, static_cast<int>(sz.width), static_cast<int>(sz.height))) {
                    m_fields->m_startedByLevelEntry = true;
                }
            }
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (!RecorderManager::get().isActive()) return;
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");
        if (m_isPracticeMode && !allowPractice) return;

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");
        if (saveMode == "Manual / Replay Buffer Only") return;

        std::string compTag = (m_fields->m_attemptStartPct > 0)
            ? std::format("{}-100%", m_fields->m_attemptStartPct)
            : "100%";

        if (RecorderManager::get().isReplayBufferMode()) {
            RecorderManager::get().saveReplayBuffer(compTag);
        } else if (scope != "Always in GD" && m_fields->m_startedByLevelEntry) {
            RecorderManager::get().stopSession(true, compTag);
            m_fields->m_startedByLevelEntry = false;
        }
    }

    void onQuit() {
        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool saveOnExit = Mod::get()->getSettingValue<bool>("save-on-exit");

        if (scope != "Always in GD" && RecorderManager::get().isActive() && m_fields->m_startedByLevelEntry) {
            RecorderManager::get().stopSession(saveOnExit, "Exit");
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
    void onOpenShadowRec(CCObject*) { ShadowRecPopup::create()->show(); }
};
