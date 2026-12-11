#include "ShadowRecPopup.hpp"
#include "RecorderManager.hpp"
#include "VideoCapture.hpp"
#include "WhitelistManager.hpp"
#include <format>

using namespace geode::prelude;

ShadowRecPopup* ShadowRecPopup::create() {
    auto ret = new ShadowRecPopup();
    if (ret && ret->init()) { ret->autorelease(); return ret; }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool ShadowRecPopup::init() {
    if (!Popup::init(420.f, 285.f)) return false;
    this->setTitle("GD ShadowRec - OBS Studio");

    auto winSize = m_mainLayer->getContentSize();
    float cx = winSize.width / 2.f;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(menu, 10);

    auto topBox = CCLayerColor::create({ 0, 0, 0, 85 }, 390.f, 26.f);
    topBox->setPosition({ cx - 195.f, winSize.height - 62.f });
    m_mainLayer->addChild(topBox);

    m_statusLabel = CCLabelBMFont::create("Status: Idle", "goldFont.fnt");
    m_statusLabel->setScale(0.5f);
    m_statusLabel->setPosition({ cx, winSize.height - 49.f });
    m_mainLayer->addChild(m_statusLabel, 5);

    auto leftBox = CCLayerColor::create({ 0, 0, 0, 75 }, 190.f, 155.f);
    leftBox->setPosition({ 15.f, 60.f });
    m_mainLayer->addChild(leftBox);

    auto mixerTitle = CCLabelBMFont::create("AUDIO MIXER", "bigFont.fnt");
    mixerTitle->setScale(0.35f); mixerTitle->setColor({ 130, 210, 255 });
    mixerTitle->setPosition({ 110.f, 203.f });
    m_mainLayer->addChild(mixerTitle, 5);

    m_mics = AudioCapture::get().getAvailableMicrophones();
    int currentIdx = static_cast<int>(Mod::get()->getSettingValue<int64_t>("mic-device-index"));
    for (size_t i = 0; i < m_mics.size(); ++i) {
        if (m_mics[i].index == currentIdx) { m_micListPos = static_cast<int>(i); break; }
    }

    std::string shortMic = m_mics[m_micListPos].name;
    if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel = CCLabelBMFont::create(shortMic.c_str(), "chatFont.fnt");
    m_micLabel->setScale(0.68f); m_micLabel->setPosition({ 110.f, 184.f });
    m_mainLayer->addChild(m_micLabel, 5);

    auto prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"); prevSpr->setScale(0.42f);
    auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(ShadowRecPopup::onPrevMic));
    prevBtn->setPosition({ 27.f, 184.f }); menu->addChild(prevBtn);

    auto nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png"); nextSpr->setFlipX(true); nextSpr->setScale(0.42f);
    auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(ShadowRecPopup::onNextMic));
    nextBtn->setPosition({ 193.f, 184.f }); menu->addChild(nextBtn);

    auto meterBg = CCLayerColor::create({ 25, 25, 25, 200 }, 160.f, 6.f);
    meterBg->setPosition({ 30.f, 168.f }); m_mainLayer->addChild(meterBg, 4);

    m_micMeterFill = CCLayerColor::create({ 60, 235, 110, 255 }, 160.f, 6.f);
    m_micMeterFill->setAnchorPoint({ 0.f, 0.f }); m_micMeterFill->setPosition({ 30.f, 168.f }); m_micMeterFill->setScaleX(0.01f);
    m_mainLayer->addChild(m_micMeterFill, 5);

    float gVol = static_cast<float>(Mod::get()->getSettingValue<double>("game-volume"));
    m_gameVolLabel = CCLabelBMFont::create(std::format("Track 1 (Game): {}%", static_cast<int>(gVol * 100)).c_str(), "bigFont.fnt");
    m_gameVolLabel->setScale(0.32f); m_gameVolLabel->setPosition({ 110.f, 152.f });
    m_mainLayer->addChild(m_gameVolLabel, 5);

    auto gameSlider = Slider::create(this, menu_selector(ShadowRecPopup::onGameSliderChanged), 0.65f);
    gameSlider->setValue(gVol / 2.0f); gameSlider->setPosition({ 110.f, 134.f });
    m_mainLayer->addChild(gameSlider, 10);

    float mVol = static_cast<float>(Mod::get()->getSettingValue<double>("mic-volume"));
    m_micVolLabel = CCLabelBMFont::create(std::format("Track 2 (Mic): {}%", static_cast<int>(mVol * 100)).c_str(), "bigFont.fnt");
    m_micVolLabel->setScale(0.32f); m_micVolLabel->setPosition({ 110.f, 106.f });
    m_mainLayer->addChild(m_micVolLabel, 5);

    auto micSlider = Slider::create(this, menu_selector(ShadowRecPopup::onMicSliderChanged), 0.65f);
    micSlider->setValue(mVol / 3.0f); micSlider->setPosition({ 110.f, 88.f });
    m_mainLayer->addChild(micSlider, 10);

    auto rightBox = CCLayerColor::create({ 0, 0, 0, 75 }, 190.f, 155.f);
    rightBox->setPosition({ 215.f, 60.f }); m_mainLayer->addChild(rightBox);

    auto modeTitle = CCLabelBMFont::create("CAPTURE PROFILE", "bigFont.fnt");
    modeTitle->setScale(0.35f); modeTitle->setColor({ 255, 200, 110 }); modeTitle->setPosition({ 310.f, 203.f });
    m_mainLayer->addChild(modeTitle, 5);

    auto scopeVal = Mod::get()->getSettingValue<std::string>("record-scope");
    m_scopeLabel = CCLabelBMFont::create(("Scope: " + scopeVal).c_str(), "chatFont.fnt");
    m_scopeLabel->setScale(0.75f); m_scopeLabel->setPosition({ 310.f, 184.f });
    m_mainLayer->addChild(m_scopeLabel, 5);

    auto scopeBtnSpr = ButtonSprite::create("Cycle Scope", "goldFont.fnt", "GJ_button_04.png", 0.5f); scopeBtnSpr->setScale(0.55f);
    auto scopeBtn = CCMenuItemSpriteExtra::create(scopeBtnSpr, this, menu_selector(ShadowRecPopup::onCycleScope));
    scopeBtn->setPosition({ 310.f, 163.f }); menu->addChild(scopeBtn);

    bool isReplay = Mod::get()->getSettingValue<bool>("replay-buffer-mode");
    m_replayLabel = CCLabelBMFont::create(isReplay ? "Mode: Replay Buffer (RAM)" : "Mode: Direct Recording", "chatFont.fnt");
    m_replayLabel->setScale(0.75f); m_replayLabel->setPosition({ 310.f, 139.f });
    m_mainLayer->addChild(m_replayLabel, 5);

    auto repBtnSpr = ButtonSprite::create("Toggle Mode", "goldFont.fnt", "GJ_button_04.png", 0.5f); repBtnSpr->setScale(0.55f);
    auto repBtn = CCMenuItemSpriteExtra::create(repBtnSpr, this, menu_selector(ShadowRecPopup::onToggleReplayMode));
    repBtn->setPosition({ 310.f, 118.f }); menu->addChild(repBtn);

    size_t wlCount = WhitelistManager::getList().size();
    m_wlCountLabel = CCLabelBMFont::create(std::format("Whitelisted Levels: {}", wlCount).c_str(), "chatFont.fnt");
    m_wlCountLabel->setScale(0.72f); m_wlCountLabel->setPosition({ 310.f, 94.f });
    m_mainLayer->addChild(m_wlCountLabel, 5);

    auto wlClrSpr = ButtonSprite::create("Clear Whitelist", "goldFont.fnt", "GJ_button_06.png", 0.45f); wlClrSpr->setScale(0.52f);
    auto wlClrBtn = CCMenuItemSpriteExtra::create(wlClrSpr, this, menu_selector(ShadowRecPopup::onClearWhitelist));
    wlClrBtn->setPosition({ 310.f, 75.f }); menu->addChild(wlClrBtn);

    bool active = RecorderManager::get().isActive();
    auto recSpr = ButtonSprite::create(active ? "Stop REC" : "Start REC", "goldFont.fnt", active ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
    recSpr->setScale(0.6f);
    m_toggleRecBtn = CCMenuItemSpriteExtra::create(recSpr, this, menu_selector(ShadowRecPopup::onToggleManualRec));
    m_toggleRecBtn->setPosition({ 68.f, 32.f }); menu->addChild(m_toggleRecBtn);

    auto saveSpr = ButtonSprite::create("Save Clip", "goldFont.fnt", "GJ_button_01.png", 0.55f); saveSpr->setScale(0.6f);
    auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(ShadowRecPopup::onSaveClipNow));
    saveBtn->setPosition({ 176.f, 32.f }); menu->addChild(saveBtn);

    auto folderSpr = ButtonSprite::create("Folder", "goldFont.fnt", "GJ_button_05.png", 0.55f); folderSpr->setScale(0.6f);
    auto folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(ShadowRecPopup::onOpenFolder));
    folderBtn->setPosition({ 272.f, 32.f }); menu->addChild(folderBtn);

    auto cfgSpr = ButtonSprite::create("Settings", "goldFont.fnt", "GJ_button_02.png", 0.55f); cfgSpr->setScale(0.6f);
    auto cfgBtn = CCMenuItemSpriteExtra::create(cfgSpr, this, menu_selector(ShadowRecPopup::onOpenSettings));
    cfgBtn->setPosition({ 355.f, 32.f }); menu->addChild(cfgBtn);

    this->schedule(schedule_selector(ShadowRecPopup::updateUI), 0.1f);
    updateUI(0.f);
    return true;
}

void ShadowRecPopup::updateUI(float) {
    float peak = AudioCapture::get().getMicPeakLevel();
    if (m_micMeterFill) {
        float clamped = std::clamp(peak, 0.01f, 1.0f);
        m_micMeterFill->setScaleX(clamped);
        if (clamped > 0.85f) m_micMeterFill->setColor({ 255, 70, 70 });
        else if (clamped > 0.6f) m_micMeterFill->setColor({ 255, 210, 60 });
        else m_micMeterFill->setColor({ 60, 235, 110 });
    }
    auto& rec = RecorderManager::get();
    if (!rec.isActive()) {
        m_statusLabel->setString("Status: Idle (Ready to record)");
        m_statusLabel->setColor({ 210, 210, 210 });
        return;
    }
    if (rec.isReplayBufferMode()) {
        auto txt = std::format("Replay Buffer: {:.1f}s buffered | RAM: {} MB", rec.getBufferedSeconds(), rec.getCurrentRamUsageMB());
        m_statusLabel->setString(txt.c_str()); m_statusLabel->setColor({ 100, 225, 255 });
    } else {
        m_statusLabel->setString("● REC: Recording video & 2 audio tracks...");
        m_statusLabel->setColor({ 255, 85, 85 });
    }
}

void ShadowRecPopup::onGameSliderChanged(CCObject* sender) {
    float val = static_cast<SliderThumb*>(sender)->getValue() * 2.0f;
    Mod::get()->setSettingValue<double>("game-volume", static_cast<double>(val));
    m_gameVolLabel->setString(std::format("Track 1 (Game): {}%", static_cast<int>(val * 100)).c_str());
}

void ShadowRecPopup::onMicSliderChanged(CCObject* sender) {
    float val = static_cast<SliderThumb*>(sender)->getValue() * 3.0f;
    Mod::get()->setSettingValue<double>("mic-volume", static_cast<double>(val));
    m_micVolLabel->setString(std::format("Track 2 (Mic): {}%", static_cast<int>(val * 100)).c_str());
}

void ShadowRecPopup::onPrevMic(CCObject*) {
    if (m_mics.empty()) return;
    m_micListPos = (m_micListPos - 1 + static_cast<int>(m_mics.size())) % static_cast<int>(m_mics.size());
    Mod::get()->setSettingValue<int64_t>("mic-device-index", m_mics[m_micListPos].index);
    std::string shortMic = m_mics[m_micListPos].name; if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel->setString(shortMic.c_str()); AudioCapture::get().restartMicrophone();
}

void ShadowRecPopup::onNextMic(CCObject*) {
    if (m_mics.empty()) return;
    m_micListPos = (m_micListPos + 1) % static_cast<int>(m_mics.size());
    Mod::get()->setSettingValue<int64_t>("mic-device-index", m_mics[m_micListPos].index);
    std::string shortMic = m_mics[m_micListPos].name; if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel->setString(shortMic.c_str()); AudioCapture::get().restartMicrophone();
}

void ShadowRecPopup::onCycleScope(CCObject*) {
    auto cur = Mod::get()->getSettingValue<std::string>("record-scope");
    std::string next = (cur == "Any Level") ? "Whitelist Only" : ((cur == "Whitelist Only") ? "Always in GD" : "Any Level");
    Mod::get()->setSettingValue<std::string>("record-scope", next);
    m_scopeLabel->setString(("Scope: " + next).c_str());
}

void ShadowRecPopup::onToggleReplayMode(CCObject*) {
    bool next = !Mod::get()->getSettingValue<bool>("replay-buffer-mode");
    Mod::get()->setSettingValue<bool>("replay-buffer-mode", next);
    m_replayLabel->setString(next ? "Mode: Replay Buffer (RAM)" : "Mode: Direct Recording");
    Notification::create("Change will apply on next session", NotificationIcon::Info)->show();
}

void ShadowRecPopup::onToggleManualRec(CCObject*) {
    auto& rec = RecorderManager::get();
    if (rec.isActive()) rec.stopSession(true, "Manual");
    else {
        auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
        VideoCapture::get().reset();
        rec.startSession("GD_Manual", static_cast<int>(sz.width), static_cast<int>(sz.height));
    }
    bool active = rec.isActive();
    auto recSpr = ButtonSprite::create(active ? "Stop REC" : "Start REC", "goldFont.fnt", active ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
    recSpr->setScale(0.6f); m_toggleRecBtn->setNormalImage(recSpr);
}

void ShadowRecPopup::onSaveClipNow(CCObject*) {
    auto& rec = RecorderManager::get();
    if (!rec.isActive()) { Notification::create("No active recording", NotificationIcon::Warning)->show(); return; }
    if (rec.isReplayBufferMode()) rec.saveReplayBuffer("Replay");
    else {
        rec.stopSession(true, "Clip");
        auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
        VideoCapture::get().reset();
        rec.startSession("GD_Session", static_cast<int>(sz.width), static_cast<int>(sz.height));
    }
}

void ShadowRecPopup::onClearWhitelist(CCObject*) {
    geode::createQuickPopup("Clear Whitelist", "Are you sure you want to remove all levels from the Whitelist?", "Cancel", "Clear All", [this](auto, bool btn2) {
        if (btn2) { WhitelistManager::clearAll(); m_wlCountLabel->setString("Whitelisted Levels: 0"); Notification::create("Whitelist cleared", NotificationIcon::Success)->show(); }
    });
}

void ShadowRecPopup::onOpenFolder(CCObject*) {
    auto outPath = Mod::get()->getSettingValue<asp::fs::Path>("output-dir");
    if (outPath.empty()) {
        outPath = Mod::get()->getSaveDir() / "clips";
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(outPath.string()), ec);
    file::openFolder(outPath);
}

void ShadowRecPopup::onOpenSettings(CCObject*) { geode::openSettingsPopup(Mod::get()); }
