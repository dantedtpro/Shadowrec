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

namespace StudioTheme {
    // Cohesive Dark Studio Palette (Obsidian / Midnight Slate / Electric Cyan & Emerald)
    constexpr ccColor3B BgOuter       = { 15, 19, 29 };
    constexpr ccColor3B CardBase      = { 22, 27, 40 };
    constexpr ccColor3B CardSubtle    = { 29, 36, 52 };
    constexpr ccColor3B CardHeader    = { 32, 41, 61 };
    constexpr ccColor3B BorderAccent  = { 54, 68, 98 };

    constexpr ccColor3B CyanPrimary   = { 56, 189, 248 };   // Sky / Electric Cyan
    constexpr ccColor3B CyanPill      = { 28, 86, 128 };
    constexpr ccColor3B IndigoPill    = { 68, 56, 138 };
    constexpr ccColor3B EmeraldPill   = { 22, 118, 82 };
    constexpr ccColor3B RosePill      = { 158, 46, 62 };
    constexpr ccColor3B SlatePill     = { 44, 53, 74 };
    constexpr ccColor3B AmberGold     = { 251, 191, 36 };
    constexpr ccColor3B MintGreen     = { 74, 222, 128 };
    constexpr ccColor3B TextPrimary   = { 241, 245, 249 };
    constexpr ccColor3B TextMuted     = { 168, 182, 206 };
}

ShadowRecPopup* ShadowRecPopup::create() {
    auto ret = new ShadowRecPopup();
    if (ret && ret->init()) { ret->autorelease(); return ret; }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

CCScale9Sprite* ShadowRecPopup::createCard(CCPoint center, CCSize size, ccColor3B color, GLubyte opacity) {
    constexpr float kScale = 0.5f;
    auto card = CCScale9Sprite::create("square02b_001.png");
    card->setColor(color);
    card->setOpacity(opacity);
    card->setContentSize({ size.width / kScale, size.height / kScale });
    card->setScale(kScale);
    card->setPosition(center);
    return card;
}

CCScale9Sprite* ShadowRecPopup::createPill(CCSize size, ccColor3B color, GLubyte opacity) {
    constexpr float kScale = 0.35f;
    auto pill = CCScale9Sprite::create("square02b_001.png");
    pill->setColor(color);
    pill->setOpacity(opacity);
    pill->setContentSize({ size.width / kScale, size.height / kScale });
    pill->setScale(kScale);
    return pill;
}

CCMenuItemSpriteExtra* ShadowRecPopup::createHelpButton(CCPoint pos, SEL_MenuHandler selector, CCMenu* menu) {
    auto spr = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
    spr->setScale(0.54f);
    auto btn = CCMenuItemSpriteExtra::create(spr, this, selector);
    btn->setPosition(pos);
    menu->addChild(btn);
    return btn;
}

bool ShadowRecPopup::init() {
    if (!Popup::init(484.f, 326.f, "GJ_square02.png")) return false;
    this->setTitle(Localization::tr("title"));

    // Deep obsidian inner backdrop that harmonizes the whole window
    auto winSize = m_mainLayer->getContentSize();
    auto innerBackdrop = createCard({ winSize.width / 2.f, winSize.height / 2.f - 10.f }, { winSize.width - 18.f, winSize.height - 34.f }, StudioTheme::BgOuter, 235);
    m_mainLayer->addChild(innerBackdrop, 1);

    m_contentContainer = CCNode::create();
    m_contentContainer->setContentSize(winSize);
    m_contentContainer->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(m_contentContainer, 5);

    rebuildUI();
    this->schedule(schedule_selector(ShadowRecPopup::updateUI), 0.06f);
    return true;
}

void ShadowRecPopup::rebuildUI() {
    if (!m_contentContainer) return;
    m_contentContainer->removeAllChildrenWithCleanup(true);
    m_listeningHotkeySlot = 0;
    m_gameSlider = nullptr;
    m_micSlider = nullptr;
    m_gameVolInput = nullptr;
    m_micVolInput = nullptr;

    this->setTitle(Localization::tr("title"));

    auto winSize = m_mainLayer->getContentSize();
    float cx = winSize.width / 2.f;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_contentContainer->addChild(menu, 20);

    // Language Switcher Pill (Top-Right, cleanly spaced next to native X button)
    auto langPill = createPill({ 62.f, 18.f }, StudioTheme::CyanPill, 245);
    auto langLbl = CCLabelBMFont::create(Localization::tr("lang_btn").c_str(), "bigFont.fnt");
    langLbl->setScale(0.23f / 0.35f);
    langLbl->setColor(StudioTheme::TextPrimary);
    langLbl->setPosition(langPill->getContentSize() / 2.f);
    langPill->addChild(langLbl);
    auto langBtn = CCMenuItemSpriteExtra::create(langPill, this, menu_selector(ShadowRecPopup::onToggleLanguage));
    langBtn->setPosition({ winSize.width - 66.f, winSize.height - 19.f });
    menu->addChild(langBtn);

    // ================= TOP TELEMETRY & STATUS BANNER =================
    m_statusBanner = createCard({ cx, winSize.height - 47.f }, { 454.f, 22.f }, StudioTheme::CardBase, 245);
    m_contentContainer->addChild(m_statusBanner, 2);

    m_statusLabel = CCLabelBMFont::create(Localization::tr("status_idle").c_str(), "bigFont.fnt");
    m_statusLabel->setScale(0.27f);
    m_statusLabel->setColor(StudioTheme::TextPrimary);
    m_statusLabel->setPosition({ cx, winSize.height - 47.f });
    m_contentContainer->addChild(m_statusLabel, 5);

    // ================= LEFT CARD: AUDIO MIXER (222 x 202) =================
    float leftCx = 126.f;
    auto leftBorder = createCard({ leftCx, 152.f }, { 224.f, 204.f }, StudioTheme::BorderAccent, 140);
    m_contentContainer->addChild(leftBorder, 1);

    auto leftCard = createCard({ leftCx, 152.f }, { 222.f, 202.f }, StudioTheme::CardBase, 245);
    m_contentContainer->addChild(leftCard, 2);

    auto leftHeader = createCard({ leftCx, 242.f }, { 222.f, 22.f }, StudioTheme::CardHeader, 250);
    m_contentContainer->addChild(leftHeader, 3);

    auto mixerTitle = CCLabelBMFont::create(Localization::tr("audio_mixer").c_str(), "bigFont.fnt");
    mixerTitle->setScale(0.29f);
    mixerTitle->setColor(StudioTheme::CyanPrimary);
    mixerTitle->setAnchorPoint({ 0.f, 0.5f });
    mixerTitle->setPosition({ 24.f, 242.f });
    m_contentContainer->addChild(mixerTitle, 5);
    createHelpButton({ 225.f, 242.f }, menu_selector(ShadowRecPopup::onHelpMixer), menu);

    // Microphone Device Selector Pill
    auto micBox = createCard({ leftCx, 218.f }, { 206.f, 20.f }, StudioTheme::CardSubtle, 245);
    m_contentContainer->addChild(micBox, 3);

    m_mics = AudioCapture::get().getAvailableMicrophones();
    int currentIdx = static_cast<int>(Mod::get()->getSettingValue<int64_t>("mic-device-index"));
    m_micListPos = 0;
    for (size_t i = 0; i < m_mics.size(); ++i) {
        if (m_mics[i].index == currentIdx) { m_micListPos = static_cast<int>(i); break; }
    }

    std::string shortMic = m_mics[m_micListPos].name;
    if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel = CCLabelBMFont::create(shortMic.c_str(), "chatFont.fnt");
    m_micLabel->setScale(0.64f);
    m_micLabel->setColor(StudioTheme::TextPrimary);
    m_micLabel->setPosition({ leftCx, 218.f });
    m_contentContainer->addChild(m_micLabel, 5);

    auto prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    prevSpr->setScale(0.34f);
    auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(ShadowRecPopup::onPrevMic));
    prevBtn->setPosition({ 32.f, 218.f });
    menu->addChild(prevBtn);

    auto nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    nextSpr->setFlipX(true);
    nextSpr->setScale(0.34f);
    auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(ShadowRecPopup::onNextMic));
    nextBtn->setPosition({ 220.f, 218.f });
    menu->addChild(nextBtn);

    // ---- Track 1 (Game Audio) Sub-panel ----
    auto t1Card = createCard({ leftCx, 178.f }, { 206.f, 52.f }, StudioTheme::CardSubtle, 240);
    m_contentContainer->addChild(t1Card, 3);

    float gVol = std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("game-volume")), 0.0f, 2.0f);
    int gPct = static_cast<int>(std::round(gVol * 100.0f));

    auto gameLbl = CCLabelBMFont::create(Localization::tr("track1_lbl").c_str(), "bigFont.fnt");
    gameLbl->setScale(0.25f);
    gameLbl->setColor(StudioTheme::CyanPrimary);
    gameLbl->setAnchorPoint({ 0.f, 0.5f });
    gameLbl->setPosition({ 30.f, 193.f });
    m_contentContainer->addChild(gameLbl, 5);

    m_gameVolInput = TextInput::create(48.f, "100");
    m_gameVolInput->setScale(0.52f);
    m_gameVolInput->setFilter("0123456789");
    m_gameVolInput->setMaxCharCount(3);
    m_gameVolInput->setString(std::to_string(gPct));
    m_gameVolInput->setCallback([this](std::string const& str) { this->onGameVolTextChanged(str); });
    m_gameVolInput->setPosition({ 195.f, 193.f });
    m_contentContainer->addChild(m_gameVolInput, 18);

    auto gPctSign = CCLabelBMFont::create("%", "bigFont.fnt");
    gPctSign->setScale(0.23f);
    gPctSign->setColor(StudioTheme::TextMuted);
    gPctSign->setPosition({ 217.f, 193.f });
    m_contentContainer->addChild(gPctSign, 5);

    auto gMeterBg = CCLayerColor::create({ 12, 16, 24, 245 }, 192.f, 4.f);
    gMeterBg->setPosition({ 30.f, 178.f });
    m_contentContainer->addChild(gMeterBg, 4);

    m_gameMeterFill = CCLayerColor::create({ 56, 189, 248, 255 }, 192.f, 4.f);
    m_gameMeterFill->setAnchorPoint({ 0.f, 0.f });
    m_gameMeterFill->setPosition({ 30.f, 178.f });
    m_gameMeterFill->setScaleX(0.01f);
    m_contentContainer->addChild(m_gameMeterFill, 5);

    m_gameSlider = Slider::create(this, menu_selector(ShadowRecPopup::onGameSliderChanged), 0.68f);
    m_gameSlider->setValue(gVol / 2.0f);
    m_gameSlider->setPosition({ leftCx, 164.f });
    m_contentContainer->addChild(m_gameSlider, 18);

    // ---- Track 2 (Mic Audio) Sub-panel ----
    auto t2Card = createCard({ leftCx, 121.f }, { 206.f, 52.f }, StudioTheme::CardSubtle, 240);
    m_contentContainer->addChild(t2Card, 3);

    float mVol = std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("mic-volume")), 0.0f, 2.0f);
    int mPct = static_cast<int>(std::round(mVol * 100.0f));

    auto micLbl = CCLabelBMFont::create(Localization::tr("track2_lbl").c_str(), "bigFont.fnt");
    micLbl->setScale(0.25f);
    micLbl->setColor(StudioTheme::MintGreen);
    micLbl->setAnchorPoint({ 0.f, 0.5f });
    micLbl->setPosition({ 30.f, 136.f });
    m_contentContainer->addChild(micLbl, 5);

    m_micVolInput = TextInput::create(48.f, "100");
    m_micVolInput->setScale(0.52f);
    m_micVolInput->setFilter("0123456789");
    m_micVolInput->setMaxCharCount(3);
    m_micVolInput->setString(std::to_string(mPct));
    m_micVolInput->setCallback([this](std::string const& str) { this->onMicVolTextChanged(str); });
    m_micVolInput->setPosition({ 195.f, 136.f });
    m_contentContainer->addChild(m_micVolInput, 18);

    auto mPctSign = CCLabelBMFont::create("%", "bigFont.fnt");
    mPctSign->setScale(0.23f);
    mPctSign->setColor(StudioTheme::TextMuted);
    mPctSign->setPosition({ 217.f, 136.f });
    m_contentContainer->addChild(mPctSign, 5);

    auto mMeterBg = CCLayerColor::create({ 12, 16, 24, 245 }, 192.f, 5.f);
    mMeterBg->setPosition({ 30.f, 121.f });
    m_contentContainer->addChild(mMeterBg, 4);

    m_micMeterFill = CCLayerColor::create({ 74, 222, 128, 255 }, 192.f, 5.f);
    m_micMeterFill->setAnchorPoint({ 0.f, 0.f });
    m_micMeterFill->setPosition({ 30.f, 121.f });
    m_micMeterFill->setScaleX(0.01f);
    m_contentContainer->addChild(m_micMeterFill, 5);

    m_micSlider = Slider::create(this, menu_selector(ShadowRecPopup::onMicSliderChanged), 0.68f);
    m_micSlider->setValue(mVol / 2.0f);
    m_micSlider->setPosition({ leftCx, 107.f });
    m_contentContainer->addChild(m_micSlider, 18);

    // ---- Bottom Mixer Pills (Mute & Noise Gate + Help ?) ----
    bool micOn = Mod::get()->getSettingValue<bool>("record-mic");
    auto mutePill = createPill({ 96.f, 22.f }, micOn ? StudioTheme::EmeraldPill : StudioTheme::RosePill, 245);
    m_micMuteLabel = CCLabelBMFont::create(Localization::tr(micOn ? "mic_toggle_on" : "mic_toggle_off").c_str(), "bigFont.fnt");
    m_micMuteLabel->setScale(0.23f / 0.35f);
    m_micMuteLabel->setColor(StudioTheme::TextPrimary);
    m_micMuteLabel->setPosition(mutePill->getContentSize() / 2.f);
    mutePill->addChild(m_micMuteLabel);
    auto muteBtn = CCMenuItemSpriteExtra::create(mutePill, this, menu_selector(ShadowRecPopup::onToggleMicMute));
    muteBtn->setPosition({ 71.f, 73.f });
    menu->addChild(muteBtn);

    double gateVal = Mod::get()->getSettingValue<double>("mic-noise-gate");
    auto gatePill = createPill({ 86.f, 22.f }, StudioTheme::SlatePill, 245);
    m_gateLabel = CCLabelBMFont::create(std::format("{} {:.2f}", Localization::tr("gate_lbl"), gateVal).c_str(), "bigFont.fnt");
    m_gateLabel->setScale(0.22f / 0.35f);
    m_gateLabel->setColor(StudioTheme::TextPrimary);
    m_gateLabel->setPosition(gatePill->getContentSize() / 2.f);
    gatePill->addChild(m_gateLabel);
    auto gateBtn = CCMenuItemSpriteExtra::create(gatePill, this, menu_selector(ShadowRecPopup::onCycleNoiseGate));
    gateBtn->setPosition({ 168.f, 73.f });
    menu->addChild(gateBtn);

    createHelpButton({ 223.f, 73.f }, menu_selector(ShadowRecPopup::onHelpMixer), menu);

    // ================= RIGHT TOP CARD: CAPTURE & LEVEL LIFECYCLE (224 x 124) =================
    float rightCx = 357.f;
    auto rightTopBorder = createCard({ rightCx, 191.f }, { 226.f, 126.f }, StudioTheme::BorderAccent, 140);
    m_contentContainer->addChild(rightTopBorder, 1);

    auto rightTopCard = createCard({ rightCx, 191.f }, { 224.f, 124.f }, StudioTheme::CardBase, 245);
    m_contentContainer->addChild(rightTopCard, 2);

    auto rightTopHeader = createCard({ rightCx, 242.f }, { 224.f, 22.f }, StudioTheme::CardHeader, 250);
    m_contentContainer->addChild(rightTopHeader, 3);

    auto modeTitle = CCLabelBMFont::create(Localization::tr("capture_profile").c_str(), "bigFont.fnt");
    modeTitle->setScale(0.29f);
    modeTitle->setColor(StudioTheme::AmberGold);
    modeTitle->setAnchorPoint({ 0.f, 0.5f });
    modeTitle->setPosition({ 253.f, 242.f });
    m_contentContainer->addChild(modeTitle, 5);
    createHelpButton({ 456.f, 242.f }, menu_selector(ShadowRecPopup::onHelpScope), menu);

    // Row 1: Recording Scope Pill Button
    auto scopeVal = Mod::get()->getSettingValue<std::string>("record-scope");
    auto scopeLbl = CCLabelBMFont::create(Localization::tr("scope_lbl").c_str(), "chatFont.fnt");
    scopeLbl->setScale(0.64f);
    scopeLbl->setColor(StudioTheme::TextMuted);
    scopeLbl->setAnchorPoint({ 0.f, 0.5f });
    scopeLbl->setPosition({ 253.f, 219.f });
    m_contentContainer->addChild(scopeLbl, 5);

    auto scopePill = createPill({ 142.f, 17.f }, StudioTheme::CyanPill, 245);
    m_scopeLabel = CCLabelBMFont::create(Localization::translateScopeValue(scopeVal).c_str(), "bigFont.fnt");
    m_scopeLabel->setScale(0.22f / 0.35f);
    m_scopeLabel->setColor(StudioTheme::TextPrimary);
    m_scopeLabel->setPosition(scopePill->getContentSize() / 2.f);
    scopePill->addChild(m_scopeLabel);
    auto scopeBtn = CCMenuItemSpriteExtra::create(scopePill, this, menu_selector(ShadowRecPopup::onCycleScope));
    scopeBtn->setPosition({ 391.f, 219.f });
    menu->addChild(scopeBtn);

    // Row 2: Capture Mode Pill Button + Help ?
    auto modeRowLbl = CCLabelBMFont::create(Localization::tr("mode_lbl").c_str(), "chatFont.fnt");
    modeRowLbl->setScale(0.64f);
    modeRowLbl->setColor(StudioTheme::TextMuted);
    modeRowLbl->setAnchorPoint({ 0.f, 0.5f });
    modeRowLbl->setPosition({ 253.f, 198.f });
    m_contentContainer->addChild(modeRowLbl, 5);

    bool isReplay = Mod::get()->getSettingValue<bool>("replay-buffer-mode");
    auto repPill = createPill({ 122.f, 17.f }, isReplay ? StudioTheme::CyanPill : StudioTheme::IndigoPill, 245);
    m_replayLabel = CCLabelBMFont::create(Localization::tr(isReplay ? "mode_replay" : "mode_direct").c_str(), "bigFont.fnt");
    m_replayLabel->setScale(0.22f / 0.35f);
    m_replayLabel->setColor(StudioTheme::TextPrimary);
    m_replayLabel->setPosition(repPill->getContentSize() / 2.f);
    repPill->addChild(m_replayLabel);
    auto repBtn = CCMenuItemSpriteExtra::create(repPill, this, menu_selector(ShadowRecPopup::onToggleReplayMode));
    repBtn->setPosition({ 381.f, 198.f });
    menu->addChild(repBtn);

    createHelpButton({ 456.f, 198.f }, menu_selector(ShadowRecPopup::onHelpMode), menu);

    // Row 3: Auto-Record on Enter + Help ?
    bool autoEnter = Mod::get()->getSettingValue<bool>("auto-record-on-enter");
    auto enterPill = createPill({ 188.f, 16.f }, autoEnter ? StudioTheme::EmeraldPill : StudioTheme::SlatePill, 245);
    m_autoEnterLabel = CCLabelBMFont::create(Localization::tr(autoEnter ? "auto_enter_on" : "auto_enter_off").c_str(), "bigFont.fnt");
    m_autoEnterLabel->setScale(0.20f / 0.35f);
    m_autoEnterLabel->setColor(StudioTheme::TextPrimary);
    m_autoEnterLabel->setPosition(enterPill->getContentSize() / 2.f);
    enterPill->addChild(m_autoEnterLabel);
    auto enterBtn = CCMenuItemSpriteExtra::create(enterPill, this, menu_selector(ShadowRecPopup::onToggleAutoEnter));
    enterBtn->setPosition({ 347.f, 177.f });
    menu->addChild(enterBtn);

    createHelpButton({ 456.f, 177.f }, menu_selector(ShadowRecPopup::onHelpLifecycle), menu);

    // Row 4: Save on Level Exit
    bool saveExit = Mod::get()->getSettingValue<bool>("save-on-exit");
    auto exitPill = createPill({ 188.f, 16.f }, saveExit ? StudioTheme::EmeraldPill : StudioTheme::SlatePill, 245);
    m_saveExitLabel = CCLabelBMFont::create(Localization::tr(saveExit ? "save_exit_on" : "save_exit_off").c_str(), "bigFont.fnt");
    m_saveExitLabel->setScale(0.20f / 0.35f);
    m_saveExitLabel->setColor(StudioTheme::TextPrimary);
    m_saveExitLabel->setPosition(exitPill->getContentSize() / 2.f);
    exitPill->addChild(m_saveExitLabel);
    auto exitBtn = CCMenuItemSpriteExtra::create(exitPill, this, menu_selector(ShadowRecPopup::onToggleSaveExit));
    exitBtn->setPosition({ 347.f, 158.f });
    menu->addChild(exitBtn);

    // Row 5: Whitelist Counter + Clear Pill
    size_t wlCount = WhitelistManager::getList().size();
    m_wlCountLabel = CCLabelBMFont::create(std::format("{} {} {}", Localization::tr("wl_count"), wlCount, Localization::tr("wl_levels_unit")).c_str(), "chatFont.fnt");
    m_wlCountLabel->setScale(0.62f);
    m_wlCountLabel->setColor(StudioTheme::TextMuted);
    m_wlCountLabel->setAnchorPoint({ 0.f, 0.5f });
    m_wlCountLabel->setPosition({ 253.f, 139.f });
    m_contentContainer->addChild(m_wlCountLabel, 5);

    auto wlClrPill = createPill({ 62.f, 15.f }, StudioTheme::RosePill, 245);
    auto wlClrLbl = CCLabelBMFont::create(Localization::tr("clear_wl").c_str(), "bigFont.fnt");
    wlClrLbl->setScale(0.20f / 0.35f);
    wlClrLbl->setColor(StudioTheme::TextPrimary);
    wlClrLbl->setPosition(wlClrPill->getContentSize() / 2.f);
    wlClrPill->addChild(wlClrLbl);
    auto wlClrBtn = CCMenuItemSpriteExtra::create(wlClrPill, this, menu_selector(ShadowRecPopup::onClearWhitelist));
    wlClrBtn->setPosition({ 430.f, 139.f });
    menu->addChild(wlClrBtn);

    // ================= RIGHT BOTTOM CARD: KEYBIND RECORDER & FPS (224 x 70) =================
    auto rightBotBorder = createCard({ rightCx, 86.f }, { 226.f, 72.f }, StudioTheme::BorderAccent, 140);
    m_contentContainer->addChild(rightBotBorder, 1);

    auto rightBotCard = createCard({ rightCx, 86.f }, { 224.f, 70.f }, StudioTheme::CardBase, 245);
    m_contentContainer->addChild(rightBotCard, 2);

    auto rightBotHeader = createCard({ rightCx, 110.f }, { 224.f, 20.f }, StudioTheme::CardHeader, 250);
    m_contentContainer->addChild(rightBotHeader, 3);

    auto hkTitle = CCLabelBMFont::create(Localization::tr("hotkeys_title").c_str(), "bigFont.fnt");
    hkTitle->setScale(0.27f);
    hkTitle->setColor(StudioTheme::MintGreen);
    hkTitle->setAnchorPoint({ 0.f, 0.5f });
    hkTitle->setPosition({ 253.f, 110.f });
    m_contentContainer->addChild(hkTitle, 5);
    createHelpButton({ 456.f, 110.f }, menu_selector(ShadowRecPopup::onHelpHotkeys), menu);

    // Keybind 1: Save Clip Combo
    auto saveHkLbl = CCLabelBMFont::create(Localization::tr("hk_save_lbl").c_str(), "chatFont.fnt");
    saveHkLbl->setScale(0.62f);
    saveHkLbl->setColor(StudioTheme::TextMuted);
    saveHkLbl->setAnchorPoint({ 0.f, 0.5f });
    saveHkLbl->setPosition({ 253.f, 89.f });
    m_contentContainer->addChild(saveHkLbl, 5);

    std::string curSaveCombo = Mod::get()->getSettingValue<std::string>("save-hotkey-combo");
    auto saveHkPill = createPill({ 128.f, 16.f }, StudioTheme::SlatePill, 245);
    m_saveHkBtnLabel = CCLabelBMFont::create(curSaveCombo.c_str(), "bigFont.fnt");
    m_saveHkBtnLabel->setScale(0.22f / 0.35f);
    m_saveHkBtnLabel->setColor(StudioTheme::AmberGold);
    m_saveHkBtnLabel->setPosition(saveHkPill->getContentSize() / 2.f);
    saveHkPill->addChild(m_saveHkBtnLabel);
    auto saveHkBtn = CCMenuItemSpriteExtra::create(saveHkPill, this, menu_selector(ShadowRecPopup::onBindSaveHotkey));
    saveHkBtn->setPosition({ 397.f, 89.f });
    menu->addChild(saveHkBtn);

    // Keybind 2: Start/Stop Recording Combo + FPS Pill
    auto recHkLbl = CCLabelBMFont::create(Localization::tr("hk_rec_lbl").c_str(), "chatFont.fnt");
    recHkLbl->setScale(0.62f);
    recHkLbl->setColor(StudioTheme::TextMuted);
    recHkLbl->setAnchorPoint({ 0.f, 0.5f });
    recHkLbl->setPosition({ 253.f, 67.f });
    m_contentContainer->addChild(recHkLbl, 5);

    std::string curRecCombo = Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo");
    auto recHkPill = createPill({ 74.f, 16.f }, StudioTheme::SlatePill, 245);
    m_recHkBtnLabel = CCLabelBMFont::create(curRecCombo.c_str(), "bigFont.fnt");
    m_recHkBtnLabel->setScale(0.21f / 0.35f);
    m_recHkBtnLabel->setColor(StudioTheme::AmberGold);
    m_recHkBtnLabel->setPosition(recHkPill->getContentSize() / 2.f);
    recHkPill->addChild(m_recHkBtnLabel);
    auto recHkBtn = CCMenuItemSpriteExtra::create(recHkPill, this, menu_selector(ShadowRecPopup::onBindRecHotkey));
    recHkBtn->setPosition({ 366.f, 67.f });
    menu->addChild(recHkBtn);

    int curFps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("fps"));
    auto fpsPill = createPill({ 52.f, 16.f }, StudioTheme::IndigoPill, 245);
    m_fpsBtnLabel = CCLabelBMFont::create(std::format("{} FPS", curFps).c_str(), "bigFont.fnt");
    m_fpsBtnLabel->setScale(0.21f / 0.35f);
    m_fpsBtnLabel->setColor(StudioTheme::CyanPrimary);
    m_fpsBtnLabel->setPosition(fpsPill->getContentSize() / 2.f);
    fpsPill->addChild(m_fpsBtnLabel);
    auto fpsBtn = CCMenuItemSpriteExtra::create(fpsPill, this, menu_selector(ShadowRecPopup::onCycleFPS));
    fpsBtn->setPosition({ 435.f, 67.f });
    menu->addChild(fpsBtn);

    // ================= BOTTOM ACTION DOCK =================
    auto dockBg = createCard({ cx, 26.f }, { 454.f, 32.f }, StudioTheme::CardBase, 245);
    m_contentContainer->addChild(dockBg, 2);

    bool active = RecorderManager::get().isActive();
    auto recSpr = ButtonSprite::create(Localization::tr(active ? "stop_rec" : "start_rec").c_str(), "goldFont.fnt", active ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
    recSpr->setScale(0.56f);
    m_toggleRecBtn = CCMenuItemSpriteExtra::create(recSpr, this, menu_selector(ShadowRecPopup::onToggleManualRec));
    m_toggleRecBtn->setPosition({ 75.f, 26.f });
    menu->addChild(m_toggleRecBtn);

    auto saveSpr = ButtonSprite::create(Localization::tr("save_clip").c_str(), "goldFont.fnt", "GJ_button_01.png", 0.55f);
    saveSpr->setScale(0.56f);
    auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(ShadowRecPopup::onSaveClipNow));
    saveBtn->setPosition({ 192.f, 26.f });
    menu->addChild(saveBtn);

    auto folderSpr = ButtonSprite::create(Localization::tr("folder").c_str(), "goldFont.fnt", "GJ_button_05.png", 0.55f);
    folderSpr->setScale(0.56f);
    auto folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(ShadowRecPopup::onOpenFolder));
    folderBtn->setPosition({ 306.f, 26.f });
    menu->addChild(folderBtn);

    auto cfgSpr = ButtonSprite::create(Localization::tr("settings").c_str(), "goldFont.fnt", "GJ_button_02.png", 0.55f);
    cfgSpr->setScale(0.56f);
    auto cfgBtn = CCMenuItemSpriteExtra::create(cfgSpr, this, menu_selector(ShadowRecPopup::onOpenSettings));
    cfgBtn->setPosition({ 410.f, 26.f });
    menu->addChild(cfgBtn);

    updateUI(0.f);
}

void ShadowRecPopup::updateUI(float) {
    if (m_listeningHotkeySlot != 0) {
        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) {
            m_listeningHotkeySlot = 0;
            if (m_saveHkBtnLabel) {
                m_saveHkBtnLabel->setString(Mod::get()->getSettingValue<std::string>("save-hotkey-combo").c_str());
                m_saveHkBtnLabel->setColor(StudioTheme::AmberGold);
            }
            if (m_recHkBtnLabel) {
                m_recHkBtnLabel->setString(Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo").c_str());
                m_recHkBtnLabel->setColor(StudioTheme::AmberGold);
            }
            return;
        }
        std::string captured = KeybindUtils::captureCurrentCombo();
        if (!captured.empty()) {
            if (m_listeningHotkeySlot == 1) {
                Mod::get()->setSettingValue<std::string>("save-hotkey-combo", captured);
                if (m_saveHkBtnLabel) {
                    m_saveHkBtnLabel->setString(captured.c_str());
                    m_saveHkBtnLabel->setColor(StudioTheme::AmberGold);
                }
            } else if (m_listeningHotkeySlot == 2) {
                Mod::get()->setSettingValue<std::string>("toggle-rec-hotkey-combo", captured);
                if (m_recHkBtnLabel) {
                    m_recHkBtnLabel->setString(captured.c_str());
                    m_recHkBtnLabel->setColor(StudioTheme::AmberGold);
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
        if (clamped > 0.85f) m_micMeterFill->setColor({ 244, 63, 94 });
        else if (clamped > 0.6f) m_micMeterFill->setColor({ 251, 191, 36 });
        else m_micMeterFill->setColor({ 74, 222, 128 });
    }

    float gamePeak = AudioCapture::get().getGamePeakLevel();
    if (m_gameMeterFill) {
        float clamped = std::clamp(gamePeak, 0.01f, 1.0f);
        m_gameMeterFill->setScaleX(clamped);
    }

    auto& rec = RecorderManager::get();
    if (!rec.isActive()) {
        m_statusLabel->setString(Localization::tr("status_idle").c_str());
        m_statusLabel->setColor(StudioTheme::TextPrimary);
        if (m_statusBanner) m_statusBanner->setColor(StudioTheme::CardBase);
        return;
    }
    if (rec.isReplayBufferMode()) {
        auto txt = Localization::isSpanish()
            ? std::format("REPLAY BUFFER ACTIVO  •  {:.1f}s EN RAM ({} MB)", rec.getBufferedSeconds(), rec.getCurrentRamUsageMB())
            : std::format("REPLAY BUFFER ACTIVE  •  {:.1f}s BUFFERED ({} MB)", rec.getBufferedSeconds(), rec.getCurrentRamUsageMB());
        m_statusLabel->setString(txt.c_str());
        m_statusLabel->setColor(StudioTheme::CyanPrimary);
        if (m_statusBanner) m_statusBanner->setColor({ 18, 42, 62 });
    } else {
        m_statusLabel->setString(Localization::tr("status_rec").c_str());
        m_statusLabel->setColor({ 251, 113, 133 });
        if (m_statusBanner) m_statusBanner->setColor({ 58, 18, 28 });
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
        m_saveHkBtnLabel->setColor(StudioTheme::CyanPrimary);
    }
}

void ShadowRecPopup::onBindRecHotkey(CCObject*) {
    m_listeningHotkeySlot = 2;
    if (m_recHkBtnLabel) {
        m_recHkBtnLabel->setString(Localization::tr("press_combo").c_str());
        m_recHkBtnLabel->setColor(StudioTheme::CyanPrimary);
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
