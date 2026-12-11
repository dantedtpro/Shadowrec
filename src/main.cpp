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
        if (!Mod::get()->getSettingValue<bool>("enabled")) return;

        // 1. Save Clip / Replay Combination
        static bool wasSavePressed = false;
        auto saveKb = KeybindUtils::parseCombo(Mod::get()->getSettingValue<std::string>("save-hotkey-combo"));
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
        auto toggleKb = KeybindUtils::parseCombo(Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo"));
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
        AudioCapture::get().init();

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        if (Mod::get()->getSettingValue<bool>("enabled") && scope == "Always in GD" && !RecorderManager::get().isActive()) {
            auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
            VideoCapture::get().reset();
            RecorderManager::get().startSession("GD_FullSession", static_cast<int>(sz.width), static_cast<int>(sz.height));
        }

        if (auto bottomMenu = this->getChildByID("bottom-menu")) {
            auto spr = CircleButtonSprite::createWithSpriteFrameName("GJ_playBtn2_001.png", 1.f, CircleBaseColor::Pink, CircleBaseSize::MediumAlt);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ShadowMenuLayer::onOpenShadowRec));
            btn->setID("shadowrec-menu-btn"_spr);
            bottomMenu->addChild(btn);
            bottomMenu->updateLayout();
        }
        return true;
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
        bool m_startedByLevelEntry = false;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        AudioCapture::get().init();
        m_fields->m_bestBeforeAttempt = level->m_normalPercent;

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
            auto badge = CCLabelBMFont::create("● REC", "bigFont.fnt");
            badge->setScale(0.35f);
            badge->setColor({ 255, 60, 60 });
            badge->setOpacity(185);
            badge->setAnchorPoint({ 0.f, 1.f });
            auto winSize = CCDirector::sharedDirector()->getWinSize();
            badge->setPosition({ 8.f, winSize.height - 6.f });
            badge->setID("rec-indicator"_spr);
            this->addChild(badge, 999);
        }
        return true;
    }

    void resetLevel() {
        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        bool isReplay = RecorderManager::get().isReplayBufferMode();
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");
        bool saveOnExit = Mod::get()->getSettingValue<bool>("save-on-exit");

        // If Save on Exit is active and the recording was started by entering this level, keep recording continuously until exit
        if (scope != "Always in GD" && !isReplay && !saveOnExit && m_fields->m_startedByLevelEntry) {
            if (RecorderManager::get().isActive() && (!m_isPracticeMode || allowPractice)) {
                int currentPct = this->getCurrentPercentInt();
                int minPct = static_cast<int>(Mod::get()->getSettingValue<int64_t>("min-percent-save"));
                auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");

                bool isNewBest = !m_isPracticeMode && (currentPct > m_fields->m_bestBeforeAttempt);
                if (isNewBest) m_fields->m_bestBeforeAttempt = currentPct;

                bool shouldKeep = false;
                if (saveMode == "All Attempts" && currentPct >= minPct) shouldKeep = true;
                else if (saveMode == "100% or New Best" && isNewBest && currentPct >= minPct) shouldKeep = true;

                RecorderManager::get().stopSession(shouldKeep, std::to_string(currentPct) + "%");
                m_fields->m_startedByLevelEntry = false;
            } else {
                RecorderManager::get().stopSession(false);
                m_fields->m_startedByLevelEntry = false;
            }
        }

        PlayLayer::resetLevel();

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

        if (RecorderManager::get().isReplayBufferMode()) {
            RecorderManager::get().saveReplayBuffer("100%");
        } else if (scope != "Always in GD" && m_fields->m_startedByLevelEntry) {
            RecorderManager::get().stopSession(true, "100%");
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
