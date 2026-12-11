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

using namespace geode::prelude;

static int getVirtualKeyFromSetting() {
    auto key = Mod::get()->getSettingValue<std::string>("save-hotkey");
    if (key == "F6") return VK_F6;
    if (key == "F7") return VK_F7;
    if (key == "F8") return VK_F8;
    if (key == "F10") return VK_F10;
    if (key == "F11") return VK_F11;
    return VK_F9;
}

static bool shouldRecordLevel(GJGameLevel* level) {
    if (!Mod::get()->getSettingValue<bool>("enabled")) return false;
    auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
    if (scope == "Siempre en GD" || scope == "Cualquier nivel") return true;
    if (scope == "Solo Whitelist") return WhitelistManager::isWhitelisted(level);
    return false;
}

class $modify(ShadowDirector, CCDirector) {
    void drawScene() {
        CCDirector::drawScene();
        static bool wasPressed = false;
        bool isPressed = (GetAsyncKeyState(getVirtualKeyFromSetting()) & 0x8000) != 0;
        if (isPressed && !wasPressed) {
            auto& rec = RecorderManager::get();
            if (rec.isActive()) {
                if (rec.isReplayBufferMode()) rec.saveReplayBuffer("Replay");
                else {
                    rec.stopSession(true, "Clip");
                    auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                    VideoCapture::get().reset();
                    rec.startSession("GD_Capture", static_cast<int>(sz.width), static_cast<int>(sz.height));
                }
            }
        }
        wasPressed = isPressed;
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
        if (Mod::get()->getSettingValue<bool>("enabled") && scope == "Siempre en GD" && !RecorderManager::get().isActive()) {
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
        Notification::create(nowInList ? "Agregado a Whitelist" : "Quitado de Whitelist", nowInList ? NotificationIcon::Success : NotificationIcon::Info)->show();
    }
};

class $modify(ShadowPlayLayer, PlayLayer) {
    struct Fields { int m_bestBeforeAttempt = 0; };

    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        AudioCapture::get().init();
        m_fields->m_bestBeforeAttempt = level->m_normalPercent;

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        if (scope != "Siempre en GD") {
            if (shouldRecordLevel(level)) {
                auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
                VideoCapture::get().reset();
                RecorderManager::get().startSession(level->m_levelName, static_cast<int>(sz.width), static_cast<int>(sz.height));
            } else {
                RecorderManager::get().stopSession(false);
            }
        }

        if (Mod::get()->getSettingValue<bool>("show-indicator") && RecorderManager::get().isActive()) {
            auto badge = CCLabelBMFont::create("● REC", "bigFont.fnt");
            badge->setScale(0.35f); badge->setColor({ 255, 60, 60 }); badge->setOpacity(185);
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

        if (scope != "Siempre en GD" && !isReplay) {
            if (RecorderManager::get().isActive() && (!m_isPracticeMode || allowPractice)) {
                int currentPct = this->getCurrentPercentInt();
                int minPct = static_cast<int>(Mod::get()->getSettingValue<int64_t>("min-percent-save"));
                auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");

                bool isNewBest = !m_isPracticeMode && (currentPct > m_fields->m_bestBeforeAttempt);
                if (isNewBest) m_fields->m_bestBeforeAttempt = currentPct;

                bool shouldKeep = false;
                if (saveMode == "Todos los intentos" && currentPct >= minPct) shouldKeep = true;
                else if (saveMode == "100% o Nuevo Record" && isNewBest && currentPct >= minPct) shouldKeep = true;

                RecorderManager::get().stopSession(shouldKeep, std::to_string(currentPct) + "%");
            } else {
                RecorderManager::get().stopSession(false);
            }
        }

        PlayLayer::resetLevel();

        if (scope != "Siempre en GD" && !isReplay && (!m_isPracticeMode || allowPractice) && shouldRecordLevel(m_level)) {
            auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
            VideoCapture::get().reset();
            RecorderManager::get().startSession(m_level->m_levelName, static_cast<int>(sz.width), static_cast<int>(sz.height));
        }
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (!RecorderManager::get().isActive()) return;
        bool allowPractice = Mod::get()->getSettingValue<bool>("record-practice");
        if (m_isPracticeMode && !allowPractice) return;

        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        auto saveMode = Mod::get()->getSettingValue<std::string>("save-mode");
        if (saveMode == "Solo manual / Replay Buffer") return;

        if (RecorderManager::get().isReplayBufferMode()) RecorderManager::get().saveReplayBuffer("100%");
        else if (scope != "Siempre en GD") RecorderManager::get().stopSession(true, "100%");
    }

    void onQuit() {
        auto scope = Mod::get()->getSettingValue<std::string>("record-scope");
        if (scope != "Siempre en GD" && RecorderManager::get().isActive()) RecorderManager::get().stopSession(false);
        PlayLayer::onQuit();
    }
};

class $modify(ShadowPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto rightMenu = this->getChildByID("right-side-menu");
        if (!rightMenu) return;
        auto spr = ButtonSprite::create("OBS", "bigFont.fnt", "GJ_button_06.png", 0.55f); spr->setScale(0.65f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ShadowPauseLayer::onOpenOBS));
        btn->setID("obs-panel-btn"_spr);
        rightMenu->addChild(btn); rightMenu->updateLayout();
    }
    void onOpenOBS(CCObject*) { ShadowRecPopup::create()->show(); }
};
