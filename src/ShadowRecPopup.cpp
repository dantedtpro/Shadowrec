#include "ShadowRecPopup.hpp"
#include "RecorderManager.hpp"
#include "VideoCapture.hpp"
#include "WhitelistManager.hpp"
#include "Localization.hpp"
#include "KeybindUtils.hpp"
#include "HelpInfoPopup.hpp"
#include <format>
#include <algorithm>

using namespace geode::prelude;

ShadowRecPopup* ShadowRecPopup::create() {
    auto ret = new ShadowRecPopup();
    if (ret && ret->init()) { ret->autorelease(); return ret; }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

CCScale9Sprite* ShadowRecPopup::createCard(CCPoint center, CCSize size, ccColor3B color, GLubyte opacity) {
    auto card = CCScale9Sprite::create("square02b_001.png");
    card->setColor(color);
    card->setOpacity(opacity);
    card->setContentSize(size);
    card->setPosition(center);
    return card;
}

CCScale9Sprite* ShadowRecPopup::createPill(CCSize size, ccColor3B color, GLubyte opacity) {
    auto pill = CCScale9Sprite::create("square02b_001.png");
    pill->setColor(color);
    pill->setOpacity(opacity);
    pill->setContentSize(size);
    return pill;
}

CCMenuItemSpriteExtra* ShadowRecPopup::createHelpButton(CCPoint pos, SEL_MenuHandler selector, CCMenu* menu) {
    auto pill = createPill({ 16.f, 16.f }, { 42, 118, 195 }, 245);
    auto qLbl = CCLabelBMFont::create("?", "bigFont.fnt");
    qLbl->setScale(0.36f);
    qLbl->setColor({ 255, 255, 255 });
    qLbl->setPosition({ 8.f, 8.5f });
    pill->addChild(qLbl);

    auto btn = CCMenuItemSpriteExtra::create(pill, this, selector);
    btn->setPosition(pos);
    menu->addChild(btn);
    return btn;
}

bool ShadowRecPopup::init() {
    if (!Popup::init(472.f, 318.f, "GJ_square02.png")) return false;
    rebuildUI();
    this->schedule(schedule_selector(ShadowRecPopup::updateUI), 0.06f);
    return true;
}

void ShadowRecPopup::rebuildUI() {
    m_mainLayer->removeAllChildrenWithCleanup(true);
    m_listeningHotkeySlot = 0;
    m_gameSlider = nullptr;
    m_micSlider = nullptr;
    m_gameVolInput = nullptr;
    m_micVolInput = nullptr;

    auto winSize = m_mainLayer->getContentSize();
    float cx = winSize.width / 2.f;

    // Custom Polished Close X Button (Top-Right)
    if (m_closeBtn) m_closeBtn->setVisible(false);

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(menu, 20);

    auto closePanel = CCScale9Sprite::create("GJ_button_06.png");
    closePanel->setContentSize({ 24.f, 24.f });
    auto closeXLbl = CCLabelBMFont::create("X", "bigFont.fnt");
    closeXLbl->setScale(0.48f);
    closeXLbl->setPosition({ 12.f, 13.f });
    closePanel->addChild(closeXLbl);
    auto closeBtn = CCMenuItemSpriteExtra::create(closePanel, this, menu_selector(Popup::onClose));
    closeBtn->setPosition({ winSize.width - 18.f, winSize.height - 18.f });
    menu->addChild(closeBtn);

    // Header Title
    this->setTitle(Localization::tr("title"));

    // Language Switcher Pill (Top-Left)
    auto langPill = createPill({ 64.f, 19.f }, { 40, 75, 125 }, 235);
    auto langLbl = CCLabelBMFont::create(Localization::tr("lang_btn").c_str(), "bigFont.fnt");
    langLbl->setScale(0.24f);
    langLbl->setColor({ 180, 225, 255 });
    langLbl->setPosition({ 32.f, 9.8f });
    langPill->addChild(langLbl);
    auto langBtn = CCMenuItemSpriteExtra::create(langPill, this, menu_selector(ShadowRecPopup::onToggleLanguage));
    langBtn->setPosition({ 48.f, winSize.height - 18.f });
    menu->addChild(langBtn);

    // ================= TOP TELEMETRY & STATUS BANNER =================
    m_statusBanner = createCard({ cx, winSize.height - 46.f }, { 442.f, 24.f }, { 12, 16, 26 }, 215);
    m_mainLayer->addChild(m_statusBanner, 2);

    m_statusLabel = CCLabelBMFont::create(Localization::tr("status_idle").c_str(), "bigFont.fnt");
    m_statusLabel->setScale(0.30f);
    m_statusLabel->setPosition({ cx, winSize.height - 46.f });
    m_mainLayer->addChild(m_statusLabel, 5);

    // ================= LEFT CARD: AUDIO MIXER (216 x 198) =================
    float leftCx = 123.f;
    auto leftCard = createCard({ leftCx, 152.f }, { 216.f, 198.f }, { 14, 18, 28 }, 200);
    m_mainLayer->addChild(leftCard, 1);

    // Card Header Strip
    auto leftHeader = createCard({ leftCx, 240.f }, { 216.f, 22.f }, { 22, 32, 52 }, 230);
    m_mainLayer->addChild(leftHeader, 2);

    auto mixerTitle = CCLabelBMFont::create(Localization::tr("audio_mixer").c_str(), "bigFont.fnt");
    mixerTitle->setScale(0.31f);
    mixerTitle->setColor({ 110, 205, 255 });
    mixerTitle->setAnchorPoint({ 0.f, 0.5f });
    mixerTitle->setPosition({ 24.f, 240.f });
    m_mainLayer->addChild(mixerTitle, 5);
    createHelpButton({ 218.f, 240.f }, menu_selector(ShadowRecPopup::onHelpMixer), menu);

    // Microphone Device Selector Pill
    auto micBox = createCard({ leftCx, 216.f }, { 200.f, 20.f }, { 22, 28, 42 }, 220);
    m_mainLayer->addChild(micBox, 2);

    m_mics = AudioCapture::get().getAvailableMicrophones();
    int currentIdx = static_cast<int>(Mod::get()->getSettingValue<int64_t>("mic-device-index"));
    m_micListPos = 0;
    for (size_t i = 0; i < m_mics.size(); ++i) {
        if (m_mics[i].index == currentIdx) { m_micListPos = static_cast<int>(i); break; }
    }

    std::string shortMic = m_mics[m_micListPos].name;
    if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel = CCLabelBMFont::create(shortMic.c_str(), "chatFont.fnt");
    m_micLabel->setScale(0.66f);
    m_micLabel->setColor({ 225, 235, 248 });
    m_micLabel->setPosition({ leftCx, 216.f });
    m_mainLayer->addChild(m_micLabel, 5);

    auto prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    prevSpr->setScale(0.36f);
    auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(ShadowRecPopup::onPrevMic));
    prevBtn->setPosition({ 32.f, 216.f });
    menu->addChild(prevBtn);

    auto nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    nextSpr->setFlipX(true);
    nextSpr->setScale(0.36f);
    auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(ShadowRecPopup::onNextMic));
    nextBtn->setPosition({ 214.f, 216.f });
    menu->addChild(nextBtn);

    // ---- Track 1 (Game Audio) Sub-panel ----
    auto t1Card = createCard({ leftCx, 177.f }, { 200.f, 50.f }, { 19, 25, 38 }, 205);
    m_mainLayer->addChild(t1Card, 2);

    float gVol = std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("game-volume")), 0.0f, 2.0f);
    int gPct = static_cast<int>(std::round(gVol * 100.0f));

    auto gameLbl = CCLabelBMFont::create(Localization::tr("track1_lbl").c_str(), "bigFont.fnt");
    gameLbl->setScale(0.27f);
    gameLbl->setColor({ 155, 215, 255 });
    gameLbl->setAnchorPoint({ 0.f, 0.5f });
    gameLbl->setPosition({ 30.f, 191.f });
    m_mainLayer->addChild(gameLbl, 5);

    m_gameVolInput = TextInput::create(48.f, "100");
    m_gameVolInput->setScale(0.55f);
    m_gameVolInput->setFilter("0123456789");
    m_gameVolInput->setMaxCharCount(3);
    m_gameVolInput->setString(std::to_string(gPct));
    m_gameVolInput->setCallback([this](std::string const& str) { this->onGameVolTextChanged(str); });
    m_gameVolInput->setPosition({ 192.f, 191.f });
    m_mainLayer->addChild(m_gameVolInput, 18);

    auto gPctSign = CCLabelBMFont::create("%", "bigFont.fnt");
    gPctSign->setScale(0.24f);
    gPctSign->setColor({ 160, 175, 195 });
    gPctSign->setPosition({ 213.f, 191.f });
    m_mainLayer->addChild(gPctSign, 5);

    auto gMeterBg = CCLayerColor::create({ 10, 14, 22, 235 }, 186.f, 4.f);
    gMeterBg->setPosition({ 30.f, 177.f });
    m_mainLayer->addChild(gMeterBg, 4);

    m_gameMeterFill = CCLayerColor::create({ 75, 195, 255, 255 }, 186.f, 4.f);
    m_gameMeterFill->setAnchorPoint({ 0.f, 0.f });
    m_gameMeterFill->setPosition({ 30.f, 177.f });
    m_gameMeterFill->setScaleX(0.01f);
    m_mainLayer->addChild(m_gameMeterFill, 5);

    m_gameSlider = Slider::create(this, menu_selector(ShadowRecPopup::onGameSliderChanged), 0.68f);
    m_gameSlider->setValue(gVol / 2.0f);
    m_gameSlider->setPosition({ leftCx, 163.f });
    m_mainLayer->addChild(m_gameSlider, 18);

    // ---- Track 2 (Mic Audio) Sub-panel ----
    auto t2Card = createCard({ leftCx, 121.f }, { 200.f, 50.f }, { 19, 25, 38 }, 205);
    m_mainLayer->addChild(t2Card, 2);

    float mVol = std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("mic-volume")), 0.0f, 2.0f);
    int mPct = static_cast<int>(std::round(mVol * 100.0f));

    auto micLbl = CCLabelBMFont::create(Localization::tr("track2_lbl").c_str(), "bigFont.fnt");
    micLbl->setScale(0.27f);
    micLbl->setColor({ 145, 245, 175 });
    micLbl->setAnchorPoint({ 0.f, 0.5f });
    micLbl->setPosition({ 30.f, 135.f });
    m_mainLayer->addChild(micLbl, 5);

    m_micVolInput = TextInput::create(48.f, "100");
    m_micVolInput->setScale(0.55f);
    m_micVolInput->setFilter("0123456789");
    m_micVolInput->setMaxCharCount(3);
    m_micVolInput->setString(std::to_string(mPct));
    m_micVolInput->setCallback([this](std::string const& str) { this->onMicVolTextChanged(str); });
    m_micVolInput->setPosition({ 192.f, 135.f });
    m_mainLayer->addChild(m_micVolInput, 18);

    auto mPctSign = CCLabelBMFont::create("%", "bigFont.fnt");
    mPctSign->setScale(0.24f);
    mPctSign->setColor({ 160, 175, 195 });
    mPctSign->setPosition({ 213.f, 135.f });
    m_mainLayer->addChild(mPctSign, 5);

    auto mMeterBg = CCLayerColor::create({ 10, 14, 22, 235 }, 186.f, 5.f);
    mMeterBg->setPosition({ 30.f, 121.f });
    m_mainLayer->addChild(mMeterBg, 4);

    m_micMeterFill = CCLayerColor::create({ 60, 235, 110, 255 }, 186.f, 5.f);
    m_micMeterFill->setAnchorPoint({ 0.f, 0.f });
    m_micMeterFill->setPosition({ 30.f, 121.f });
    m_micMeterFill->setScaleX(0.01f);
    m_mainLayer->addChild(m_micMeterFill, 5);

    m_micSlider = Slider::create(this, menu_selector(ShadowRecPopup::onMicSliderChanged), 0.68f);
    m_micSlider->setValue(mVol / 2.0f);
    m_micSlider->setPosition({ leftCx, 107.f });
    m_mainLayer->addChild(m_micSlider, 18);

    // ---- Bottom Mixer Pills (Mute & Noise Gate) ----
    bool micOn = Mod::get()->getSettingValue<bool>("record-mic");
    auto mutePill = createPill({ 96.f, 22.f }, micOn ? ccColor3B{ 30, 130, 72 } : ccColor3B{ 155, 45, 45 }, 240);
    m_micMuteLabel = CCLabelBMFont::create(Localization::tr(micOn ? "mic_toggle_on" : "mic_toggle_off").c_str(), "bigFont.fnt");
    m_micMuteLabel->setScale(0.25f);
    m_micMuteLabel->setPosition({ 48.f, 11.2f });
    mutePill->addChild(m_micMuteLabel);
    auto muteBtn = CCMenuItemSpriteExtra::create(mutePill, this, menu_selector(ShadowRecPopup::onToggleMicMute));
    muteBtn->setPosition({ 71.f, 74.f });
    menu->addChild(muteBtn);

    double gateVal = Mod::get()->getSettingValue<double>("mic-noise-gate");
    auto gatePill = createPill({ 98.f, 22.f }, { 42, 54, 78 }, 240);
    m_gateLabel = CCLabelBMFont::create(std::format("{} {:.2f}", Localization::tr("gate_lbl"), gateVal).c_str(), "bigFont.fnt");
    m_gateLabel->setScale(0.25f);
    m_gateLabel->setColor({ 210, 228, 250 });
    m_gateLabel->setPosition({ 49.f, 11.2f });
    gatePill->addChild(m_gateLabel);
    auto gateBtn = CCMenuItemSpriteExtra::create(gatePill, this, menu_selector(ShadowRecPopup::onCycleNoiseGate));
    gateBtn->setPosition({ 174.f, 74.f });
    menu->addChild(gateBtn);

    // ================= RIGHT TOP CARD: CAPTURE & LEVEL LIFECYCLE (218 x 122) =================
    float rightCx = 348.f;
    auto rightTopCard = createCard({ rightCx, 190.f }, { 218.f, 122.f }, { 14, 18, 28 }, 200);
    m_mainLayer->addChild(rightTopCard, 1);

    auto rightTopHeader = createCard({ rightCx, 240.f }, { 218.f, 22.f }, { 38, 30, 18 }, 230);
    m_mainLayer->addChild(rightTopHeader, 2);

    auto modeTitle = CCLabelBMFont::create(Localization::tr("capture_profile").c_str(), "bigFont.fnt");
    modeTitle->setScale(0.30f);
    modeTitle->setColor({ 255, 205, 110 });
    modeTitle->setAnchorPoint({ 0.f, 0.5f });
    modeTitle->setPosition({ 247.f, 240.f });
    m_mainLayer->addChild(modeTitle, 5);
    createHelpButton({ 444.f, 240.f }, menu_selector(ShadowRecPopup::onHelpScope), menu);

    // Row 1: Recording Scope Pill Button
    auto scopeVal = Mod::get()->getSettingValue<std::string>("record-scope");
    auto scopeLbl = CCLabelBMFont::create(Localization::tr("scope_lbl").c_str(), "chatFont.fnt");
    scopeLbl->setScale(0.66f);
    scopeLbl->setColor({ 200, 212, 230 });
    scopeLbl->setAnchorPoint({ 0.f, 0.5f });
    scopeLbl->setPosition({ 247.f, 217.f });
    m_mainLayer->addChild(scopeLbl, 5);

    auto scopePill = createPill({ 136.f, 18.f }, { 42, 82, 130 }, 240);
    m_scopeLabel = CCLabelBMFont::create(Localization::translateScopeValue(scopeVal).c_str(), "bigFont.fnt");
    m_scopeLabel->setScale(0.24f);
    m_scopeLabel->setColor({ 220, 240, 255 });
    m_scopeLabel->setPosition({ 68.f, 9.2f });
    scopePill->addChild(m_scopeLabel);
    auto scopeBtn = CCMenuItemSpriteExtra::create(scopePill, this, menu_selector(ShadowRecPopup::onCycleScope));
    scopeBtn->setPosition({ 380.f, 217.f });
    menu->addChild(scopeBtn);

    // Row 2: Capture Mode Pill Button + Help ?
    auto modeRowLbl = CCLabelBMFont::create(Localization::tr("mode_lbl").c_str(), "chatFont.fnt");
    modeRowLbl->setScale(0.66f);
    modeRowLbl->setColor({ 200, 212, 230 });
    modeRowLbl->setAnchorPoint({ 0.f, 0.5f });
    modeRowLbl->setPosition({ 247.f, 196.f });
    m_mainLayer->addChild(modeRowLbl, 5);

    bool isReplay = Mod::get()->getSettingValue<bool>("replay-buffer-mode");
    auto repPill = createPill({ 116.f, 18.f }, isReplay ? ccColor3B{ 38, 105, 145 } : ccColor3B{ 75, 55, 125 }, 240);
    m_replayLabel = CCLabelBMFont::create(Localization::tr(isReplay ? "mode_replay" : "mode_direct").c_str(), "bigFont.fnt");
    m_replayLabel->setScale(0.24f);
    m_replayLabel->setColor({ 235, 245, 255 });
    m_replayLabel->setPosition({ 58.f, 9.2f });
    repPill->addChild(m_replayLabel);
    auto repBtn = CCMenuItemSpriteExtra::create(repPill, this, menu_selector(ShadowRecPopup::onToggleReplayMode));
    repBtn->setPosition({ 370.f, 196.f });
    menu->addChild(repBtn);

    createHelpButton({ 444.f, 196.f }, menu_selector(ShadowRecPopup::onHelpMode), menu);

    // Row 3: Auto-Record on Enter + Help ?
    bool autoEnter = Mod::get()->getSettingValue<bool>("auto-record-on-enter");
    auto enterPill = createPill({ 182.f, 17.f }, autoEnter ? ccColor3B{ 30, 122, 68 } : ccColor3B{ 52, 58, 72 }, 240);
    m_autoEnterLabel = CCLabelBMFont::create(Localization::tr(autoEnter ? "auto_enter_on" : "auto_enter_off").c_str(), "bigFont.fnt");
    m_autoEnterLabel->setScale(0.22f);
    m_autoEnterLabel->setPosition({ 91.f, 8.8f });
    enterPill->addChild(m_autoEnterLabel);
    auto enterBtn = CCMenuItemSpriteExtra::create(enterPill, this, menu_selector(ShadowRecPopup::onToggleAutoEnter));
    enterBtn->setPosition({ 338.f, 175.f });
    menu->addChild(enterBtn);

    createHelpButton({ 444.f, 175.f }, menu_selector(ShadowRecPopup::onHelpLifecycle), menu);

    // Row 4: Save on Level Exit
    bool saveExit = Mod::get()->getSettingValue<bool>("save-on-exit");
    auto exitPill = createPill({ 182.f, 17.f }, saveExit ? ccColor3B{ 30, 122, 68 } : ccColor3B{ 52, 58, 72 }, 240);
    m_saveExitLabel = CCLabelBMFont::create(Localization::tr(saveExit ? "save_exit_on" : "save_exit_off").c_str(), "bigFont.fnt");
    m_saveExitLabel->setScale(0.22f);
    m_saveExitLabel->setPosition({ 91.f, 8.8f });
    exitPill->addChild(m_saveExitLabel);
    auto exitBtn = CCMenuItemSpriteExtra::create(exitPill, this, menu_selector(ShadowRecPopup::onToggleSaveExit));
    exitBtn->setPosition({ 338.f, 155.f });
    menu->addChild(exitBtn);

    // Row 5: Whitelist Counter + Clear Pill
    size_t wlCount = WhitelistManager::getList().size();
    m_wlCountLabel = CCLabelBMFont::create(std::format("{} {} {}", Localization::tr("wl_count"), wlCount, Localization::tr("wl_levels_unit")).c_str(), "chatFont.fnt");
    m_wlCountLabel->setScale(0.64f);
    m_wlCountLabel->setColor({ 195, 210, 228 });
    m_wlCountLabel->setAnchorPoint({ 0.f, 0.5f });
    m_wlCountLabel->setPosition({ 247.f, 137.f });
    m_mainLayer->addChild(m_wlCountLabel, 5);

    auto wlClrPill = createPill({ 62.f, 15.f }, { 150, 45, 45 }, 240);
    auto wlClrLbl = CCLabelBMFont::create(Localization::tr("clear_wl").c_str(), "bigFont.fnt");
    wlClrLbl->setScale(0.21f);
    wlClrLbl->setPosition({ 31.f, 7.8f });
    wlClrPill->addChild(wlClrLbl);
    auto wlClrBtn = CCMenuItemSpriteExtra::create(wlClrPill, this, menu_selector(ShadowRecPopup::onClearWhitelist));
    wlClrBtn->setPosition({ 419.f, 137.f });
    menu->addChild(wlClrBtn);

    // ================= RIGHT BOTTOM CARD: KEYBIND RECORDER & FPS (218 x 68) =================
    auto rightBotCard = createCard({ rightCx, 87.f }, { 218.f, 68.f }, { 14, 18, 28 }, 200);
    m_mainLayer->addChild(rightBotCard, 1);

    auto rightBotHeader = createCard({ rightCx, 110.f }, { 218.f, 20.f }, { 20, 38, 30 }, 230);
    m_mainLayer->addChild(rightBotHeader, 2);

    auto hkTitle = CCLabelBMFont::create(Localization::tr("hotkeys_title").c_str(), "bigFont.fnt");
    hkTitle->setScale(0.28f);
    hkTitle->setColor({ 145, 245, 175 });
    hkTitle->setAnchorPoint({ 0.f, 0.5f });
    hkTitle->setPosition({ 247.f, 110.f });
    m_mainLayer->addChild(hkTitle, 5);
    createHelpButton({ 444.f, 110.f }, menu_selector(ShadowRecPopup::onHelpHotkeys), menu);

    // Keybind 1: Save Clip Combo
    auto saveHkLbl = CCLabelBMFont::create(Localization::tr("hk_save_lbl").c_str(), "chatFont.fnt");
    saveHkLbl->setScale(0.64f);
    saveHkLbl->setColor({ 200, 212, 230 });
    saveHkLbl->setAnchorPoint({ 0.f, 0.5f });
    saveHkLbl->setPosition({ 247.f, 89.f });
    m_mainLayer->addChild(saveHkLbl, 5);

    std::string curSaveCombo = Mod::get()->getSettingValue<std::string>("save-hotkey-combo");
    auto saveHkPill = createPill({ 124.f, 17.f }, { 36, 46, 68 }, 245);
    m_saveHkBtnLabel = CCLabelBMFont::create(curSaveCombo.c_str(), "bigFont.fnt");
    m_saveHkBtnLabel->setScale(0.24f);
    m_saveHkBtnLabel->setColor({ 255, 230, 115 });
    m_saveHkBtnLabel->setPosition({ 62.f, 8.8f });
    saveHkPill->addChild(m_saveHkBtnLabel);
    auto saveHkBtn = CCMenuItemSpriteExtra::create(saveHkPill, this, menu_selector(ShadowRecPopup::onBindSaveHotkey));
    saveHkBtn->setPosition({ 388.f, 89.f });
    menu->addChild(saveHkBtn);

    // Keybind 2: Start/Stop Recording Combo + FPS Pill
    auto recHkLbl = CCLabelBMFont::create(Localization::tr("hk_rec_lbl").c_str(), "chatFont.fnt");
    recHkLbl->setScale(0.64f);
    recHkLbl->setColor({ 200, 212, 230 });
    recHkLbl->setAnchorPoint({ 0.f, 0.5f });
    recHkLbl->setPosition({ 247.f, 67.f });
    m_mainLayer->addChild(recHkLbl, 5);

    std::string curRecCombo = Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo");
    auto recHkPill = createPill({ 72.f, 17.f }, { 36, 46, 68 }, 245);
    m_recHkBtnLabel = CCLabelBMFont::create(curRecCombo.c_str(), "bigFont.fnt");
    m_recHkBtnLabel->setScale(0.22f);
    m_recHkBtnLabel->setColor({ 255, 230, 115 });
    m_recHkBtnLabel->setPosition({ 36.f, 8.8f });
    recHkPill->addChild(m_recHkBtnLabel);
    auto recHkBtn = CCMenuItemSpriteExtra::create(recHkPill, this, menu_selector(ShadowRecPopup::onBindRecHotkey));
    recHkBtn->setPosition({ 358.f, 67.f });
    menu->addChild(recHkBtn);

    int curFps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("fps"));
    auto fpsPill = createPill({ 50.f, 17.f }, { 58, 42, 105 }, 245);
    m_fpsBtnLabel = CCLabelBMFont::create(std::format("{} FPS", curFps).c_str(), "bigFont.fnt");
    m_fpsBtnLabel->setScale(0.22f);
    m_fpsBtnLabel->setColor({ 185, 225, 255 });
    m_fpsBtnLabel->setPosition({ 25.f, 8.8f });
    fpsPill->addChild(m_fpsBtnLabel);
    auto fpsBtn = CCMenuItemSpriteExtra::create(fpsPill, this, menu_selector(ShadowRecPopup::onCycleFPS));
    fpsBtn->setPosition({ 425.f, 67.f });
    menu->addChild(fpsBtn);

    // ================= BOTTOM ACTION DOCK =================
    auto dockBg = createCard({ cx, 26.f }, { 442.f, 32.f }, { 10, 14, 22 }, 195);
    m_mainLayer->addChild(dockBg, 1);

    bool active = RecorderManager::get().isActive();
    auto recSpr = ButtonSprite::create(Localization::tr(active ? "stop_rec" : "start_rec").c_str(), "goldFont.fnt", active ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
    recSpr->setScale(0.56f);
    m_toggleRecBtn = CCMenuItemSpriteExtra::create(recSpr, this, menu_selector(ShadowRecPopup::onToggleManualRec));
    m_toggleRecBtn->setPosition({ 74.f, 26.f });
    menu->addChild(m_toggleRecBtn);

    auto saveSpr = ButtonSprite::create(Localization::tr("save_clip").c_str(), "goldFont.fnt", "GJ_button_01.png", 0.55f);
    saveSpr->setScale(0.56f);
    auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(ShadowRecPopup::onSaveClipNow));
    saveBtn->setPosition({ 190.f, 26.f });
    menu->addChild(saveBtn);

    auto folderSpr = ButtonSprite::create(Localization::tr("folder").c_str(), "goldFont.fnt", "GJ_button_05.png", 0.55f);
    folderSpr->setScale(0.56f);
    auto folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(ShadowRecPopup::onOpenFolder));
    folderBtn->setPosition({ 302.f, 26.f });
    menu->addChild(folderBtn);

    auto cfgSpr = ButtonSprite::create(Localization::tr("settings").c_str(), "goldFont.fnt", "GJ_button_02.png", 0.55f);
    cfgSpr->setScale(0.56f);
    auto cfgBtn = CCMenuItemSpriteExtra::create(cfgSpr, this, menu_selector(ShadowRecPopup::onOpenSettings));
    cfgBtn->setPosition({ 404.f, 26.f });
    menu->addChild(cfgBtn);

    updateUI(0.f);
}

void ShadowRecPopup::updateUI(float) {
    if (m_listeningHotkeySlot != 0) {
        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) {
            m_listeningHotkeySlot = 0;
            if (m_saveHkBtnLabel) {
                m_saveHkBtnLabel->setString(Mod::get()->getSettingValue<std::string>("save-hotkey-combo").c_str());
                m_saveHkBtnLabel->setColor({ 255, 230, 115 });
            }
            if (m_recHkBtnLabel) {
                m_recHkBtnLabel->setString(Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo").c_str());
                m_recHkBtnLabel->setColor({ 255, 230, 115 });
            }
            return;
        }
        std::string captured = KeybindUtils::captureCurrentCombo();
        if (!captured.empty()) {
            if (m_listeningHotkeySlot == 1) {
                Mod::get()->setSettingValue<std::string>("save-hotkey-combo", captured);
                if (m_saveHkBtnLabel) {
                    m_saveHkBtnLabel->setString(captured.c_str());
                    m_saveHkBtnLabel->setColor({ 255, 230, 115 });
                }
            } else if (m_listeningHotkeySlot == 2) {
                Mod::get()->setSettingValue<std::string>("toggle-rec-hotkey-combo", captured);
                if (m_recHkBtnLabel) {
                    m_recHkBtnLabel->setString(captured.c_str());
                    m_recHkBtnLabel->setColor({ 255, 230, 115 });
                }
            }
            m_listeningHotkeySlot = 0;
            Notification::create(Localization::tr("combo_saved") + captured, NotificationIcon::Success)->show();
        }
    }

    float micPeak = AudioCapture::get().getMicPeakLevel();
    if (m_micMeterFill) {
        float clamped = std::clamp(micPeak, 0.01f, 1.0f);
        m_micMeterFill->setScaleX(clamped);
        if (clamped > 0.85f) m_micMeterFill->setColor({ 255, 70, 70 });
        else if (clamped > 0.6f) m_micMeterFill->setColor({ 255, 210, 60 });
        else m_micMeterFill->setColor({ 60, 235, 110 });
    }

    float gamePeak = AudioCapture::get().getGamePeakLevel();
    if (m_gameMeterFill) {
        float clamped = std::clamp(gamePeak, 0.01f, 1.0f);
        m_gameMeterFill->setScaleX(clamped);
    }

    auto& rec = RecorderManager::get();
    if (!rec.isActive()) {
        m_statusLabel->setString(Localization::tr("status_idle").c_str());
        m_statusLabel->setColor({ 205, 215, 230 });
        if (m_statusBanner) m_statusBanner->setColor({ 12, 16, 26 });
        return;
    }
    if (rec.isReplayBufferMode()) {
        auto txt = Localization::isSpanish()
            ? std::format("REPLAY BUFFER ACTIVO  •  {:.1f}s EN RAM ({} MB)", rec.getBufferedSeconds(), rec.getCurrentRamUsageMB())
            : std::format("REPLAY BUFFER ACTIVE  •  {:.1f}s BUFFERED ({} MB)", rec.getBufferedSeconds(), rec.getCurrentRamUsageMB());
        m_statusLabel->setString(txt.c_str());
        m_statusLabel->setColor({ 115, 225, 255 });
        if (m_statusBanner) m_statusBanner->setColor({ 14, 34, 48 });
    } else {
        m_statusLabel->setString(Localization::tr("status_rec").c_str());
        m_statusLabel->setColor({ 255, 95, 95 });
        if (m_statusBanner) m_statusBanner->setColor({ 48, 14, 18 });
    }
}

void ShadowRecPopup::onGameVolTextChanged(std::string const& str) {
    if (m_updatingInputs) return;
    int pct = 0;
    if (!str.empty()) {
        try { pct = std::stoi(str); } catch (...) { pct = 0; }
    }
    pct = std::clamp(pct, 0, 200);
    double vol = static_cast<double>(pct) / 100.0;

    m_updatingInputs = true;
    Mod::get()->setSettingValue<double>("game-volume", vol);
    if (m_gameSlider) m_gameSlider->setValue(static_cast<float>(vol / 2.0));
    m_updatingInputs = false;
}

void ShadowRecPopup::onMicVolTextChanged(std::string const& str) {
    if (m_updatingInputs) return;
    int pct = 0;
    if (!str.empty()) {
        try { pct = std::stoi(str); } catch (...) { pct = 0; }
    }
    pct = std::clamp(pct, 0, 200);
    double vol = static_cast<double>(pct) / 100.0;

    m_updatingInputs = true;
    Mod::get()->setSettingValue<double>("mic-volume", vol);
    if (m_micSlider) m_micSlider->setValue(static_cast<float>(vol / 2.0));
    m_updatingInputs = false;
}

void ShadowRecPopup::onGameSliderChanged(CCObject* sender) {
    if (m_updatingInputs) return;
    float val = std::clamp(static_cast<SliderThumb*>(sender)->getValue() * 2.0f, 0.0f, 2.0f);
    Mod::get()->setSettingValue<double>("game-volume", static_cast<double>(val));
    int pct = static_cast<int>(std::round(val * 100.0f));
    m_updatingInputs = true;
    if (m_gameVolInput) m_gameVolInput->setString(std::to_string(pct));
    m_updatingInputs = false;
}

void ShadowRecPopup::onMicSliderChanged(CCObject* sender) {
    if (m_updatingInputs) return;
    float val = std::clamp(static_cast<SliderThumb*>(sender)->getValue() * 2.0f, 0.0f, 2.0f);
    Mod::get()->setSettingValue<double>("mic-volume", static_cast<double>(val));
    int pct = static_cast<int>(std::round(val * 100.0f));
    m_updatingInputs = true;
    if (m_micVolInput) m_micVolInput->setString(std::to_string(pct));
    m_updatingInputs = false;
}

void ShadowRecPopup::onToggleLanguage(CCObject*) {
    std::string next = Localization::isSpanish() ? "English" : "Español";
    Mod::get()->setSettingValue<std::string>("language", next);
    rebuildUI();
}

void ShadowRecPopup::onPrevMic(CCObject*) {
    if (m_mics.empty()) return;
    m_micListPos = (m_micListPos - 1 + static_cast<int>(m_mics.size())) % static_cast<int>(m_mics.size());
    Mod::get()->setSettingValue<int64_t>("mic-device-index", m_mics[m_micListPos].index);
    std::string shortMic = m_mics[m_micListPos].name;
    if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel->setString(shortMic.c_str());
    AudioCapture::get().restartMicrophone();
}

void ShadowRecPopup::onNextMic(CCObject*) {
    if (m_mics.empty()) return;
    m_micListPos = (m_micListPos + 1) % static_cast<int>(m_mics.size());
    Mod::get()->setSettingValue<int64_t>("mic-device-index", m_mics[m_micListPos].index);
    std::string shortMic = m_mics[m_micListPos].name;
    if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel->setString(shortMic.c_str());
    AudioCapture::get().restartMicrophone();
}

void ShadowRecPopup::onToggleMicMute(CCObject*) {
    bool next = !Mod::get()->getSettingValue<bool>("record-mic");
    Mod::get()->setSettingValue<bool>("record-mic", next);
    rebuildUI();
}

void ShadowRecPopup::onCycleNoiseGate(CCObject*) {
    double cur = Mod::get()->getSettingValue<double>("mic-noise-gate");
    double next = 0.0;
    if (cur < 0.005) next = 0.01;
    else if (cur < 0.015) next = 0.02;
    else if (cur < 0.035) next = 0.05;
    else next = 0.0;
    Mod::get()->setSettingValue<double>("mic-noise-gate", next);
    if (m_gateLabel) m_gateLabel->setString(std::format("{} {:.2f}", Localization::tr("gate_lbl"), next).c_str());
}

void ShadowRecPopup::onCycleScope(CCObject*) {
    auto cur = Mod::get()->getSettingValue<std::string>("record-scope");
    std::string next = (cur == "Any Level") ? "Whitelist Only" : ((cur == "Whitelist Only") ? "Always in GD" : "Any Level");
    Mod::get()->setSettingValue<std::string>("record-scope", next);
    if (m_scopeLabel) m_scopeLabel->setString(Localization::translateScopeValue(next).c_str());
}

void ShadowRecPopup::onToggleReplayMode(CCObject*) {
    bool next = !Mod::get()->getSettingValue<bool>("replay-buffer-mode");
    Mod::get()->setSettingValue<bool>("replay-buffer-mode", next);
    rebuildUI();
    Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
}

void ShadowRecPopup::onToggleAutoEnter(CCObject*) {
    bool next = !Mod::get()->getSettingValue<bool>("auto-record-on-enter");
    Mod::get()->setSettingValue<bool>("auto-record-on-enter", next);
    rebuildUI();
}

void ShadowRecPopup::onToggleSaveExit(CCObject*) {
    bool next = !Mod::get()->getSettingValue<bool>("save-on-exit");
    Mod::get()->setSettingValue<bool>("save-on-exit", next);
    rebuildUI();
}

void ShadowRecPopup::onClearWhitelist(CCObject*) {
    geode::createQuickPopup(
        Localization::tr("wl_clear_title"),
        Localization::tr("wl_clear_body"),
        Localization::tr("cancel"),
        Localization::tr("clear_all"),
        [this](auto, bool btn2) {
            if (btn2) {
                WhitelistManager::clearAll();
                if (m_wlCountLabel) {
                    m_wlCountLabel->setString(std::format("{} 0 {}", Localization::tr("wl_count"), Localization::tr("wl_levels_unit")).c_str());
                }
                Notification::create(Localization::tr("wl_cleared"), NotificationIcon::Success)->show();
            }
        }
    );
}

void ShadowRecPopup::onBindSaveHotkey(CCObject*) {
    m_listeningHotkeySlot = 1;
    if (m_saveHkBtnLabel) {
        m_saveHkBtnLabel->setString(Localization::tr("press_combo").c_str());
        m_saveHkBtnLabel->setColor({ 110, 240, 255 });
    }
}

void ShadowRecPopup::onBindRecHotkey(CCObject*) {
    m_listeningHotkeySlot = 2;
    if (m_recHkBtnLabel) {
        m_recHkBtnLabel->setString(Localization::tr("press_combo").c_str());
        m_recHkBtnLabel->setColor({ 110, 240, 255 });
    }
}

void ShadowRecPopup::onCycleFPS(CCObject*) {
    int cur = static_cast<int>(Mod::get()->getSettingValue<int64_t>("fps"));
    int next = 60;
    if (cur < 60) next = 60;
    else if (cur < 120) next = 120;
    else if (cur < 144) next = 144;
    else if (cur < 240) next = 240;
    else next = 30;
    Mod::get()->setSettingValue<int64_t>("fps", next);
    if (m_fpsBtnLabel) m_fpsBtnLabel->setString(std::format("{} FPS", next).c_str());
    Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
}

void ShadowRecPopup::onToggleManualRec(CCObject*) {
    auto& rec = RecorderManager::get();
    if (rec.isActive()) {
        rec.stopSession(true, "Manual");
    } else {
        auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
        VideoCapture::get().reset();
        rec.startSession("GD_Manual", static_cast<int>(sz.width), static_cast<int>(sz.height));
    }
    bool active = rec.isActive();
    auto recSpr = ButtonSprite::create(Localization::tr(active ? "stop_rec" : "start_rec").c_str(), "goldFont.fnt", active ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
    recSpr->setScale(0.56f);
    m_toggleRecBtn->setNormalImage(recSpr);
}

void ShadowRecPopup::onSaveClipNow(CCObject*) {
    auto& rec = RecorderManager::get();
    if (!rec.isActive()) {
        Notification::create(Localization::tr("no_active_rec"), NotificationIcon::Warning)->show();
        return;
    }
    if (rec.isReplayBufferMode()) {
        rec.saveReplayBuffer("Replay");
    } else {
        rec.stopSession(true, "Clip");
        auto sz = CCEGLView::sharedOpenGLView()->getFrameSize();
        VideoCapture::get().reset();
        rec.startSession("GD_Session", static_cast<int>(sz.width), static_cast<int>(sz.height));
    }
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

void ShadowRecPopup::onOpenSettings(CCObject*) {
    geode::openSettingsPopup(Mod::get());
}

void ShadowRecPopup::onHelpMixer(CCObject*) {
    HelpInfoPopup::create(Localization::tr("help_mixer_title"), Localization::tr("help_mixer_body"))->show();
}

void ShadowRecPopup::onHelpScope(CCObject*) {
    HelpInfoPopup::create(Localization::tr("help_scope_title"), Localization::tr("help_scope_body"))->show();
}

void ShadowRecPopup::onHelpMode(CCObject*) {
    HelpInfoPopup::create(Localization::tr("help_mode_title"), Localization::tr("help_mode_body"))->show();
}

void ShadowRecPopup::onHelpLifecycle(CCObject*) {
    HelpInfoPopup::create(Localization::tr("help_lifecycle_title"), Localization::tr("help_lifecycle_body"))->show();
}

void ShadowRecPopup::onHelpHotkeys(CCObject*) {
    HelpInfoPopup::create(Localization::tr("help_hotkeys_title"), Localization::tr("help_hotkeys_body"))->show();
}
