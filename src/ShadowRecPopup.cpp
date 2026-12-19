#include "ShadowRecPopup.hpp"
#include "RecorderManager.hpp"
#include "ReplayEstimator.hpp"
#include "VideoCapture.hpp"
#include "WhitelistManager.hpp"
#include "Localization.hpp"
#include "SettingsCache.hpp"
#include "KeybindUtils.hpp"
#include "HelpInfoPopup.hpp"
#include "WinPathUtils.hpp"
#include <format>
#include <algorithm>
#include <cmath>
#include <filesystem>

using namespace geode::prelude;

namespace NativeTheme {
    // Bright GD Royal Studio Palette
    constexpr ccColor3B CardDark      = { 26, 58, 118 };
    constexpr ccColor3B CardInner     = { 40, 82, 158 };
    constexpr ccColor3B PillNeutral   = { 58, 102, 178 };
    constexpr ccColor3B PillActive    = { 42, 194, 104 };  // Bright Emerald (Installed / ON)
    constexpr ccColor3B PillDanger    = { 224, 68, 62 };   // Vivid Coral Red (Not Installed / Stop)
    constexpr ccColor3B PillBlue      = { 52, 136, 228 };  // Bright Azure
    constexpr ccColor3B TextWhite     = { 250, 252, 255 };
    constexpr ccColor3B TextSoft      = { 206, 224, 250 };
    constexpr ccColor3B TextGold      = { 255, 224, 96 };
    constexpr ccColor3B TextCyan      = { 146, 232, 255 };
}

// Number of audio tracks the output file will contain: Game + Mic (or 1 mixed) + enabled per-application tracks.
static int effectiveAudioTrackCount() {
    return shadowrec::currentAudioTrackCount();
}

// Sources shown in the mixer: Game + Mic (or the mixed pair) + every enabled extra track with an app set.
static int mixerTrackCount() {
    auto* mod = Mod::get();
    int n = 2;
    if (ExtraAudioTrack::isSupported()) {
        for (int i = 1; i <= 3; ++i) {
            std::string key = std::format("extra{}-", i);
            if (mod->getSettingValue<bool>(key + "enabled") &&
                !mod->getSettingValue<std::string>(key + "process").empty()) {
                ++n;
            }
        }
    }
    return n;
}

// Mixer for the per-application tracks: one row per track (pick .exe, on/off, volume, meter).
class ExtraMixerPopup : public geode::Popup {
    CCLayerColor* m_meter[3] = {};
    CCLabelBMFont* m_status[3] = {};
    CCLabelBMFont* m_volLabel[3] = {};
    CCLabelBMFont* m_name[3] = {};
    std::string m_lastName[3];
    std::string m_lastStatus[3];

    bool init() override {
        if (!Popup::init(320.f, 226.f, "GJ_square02.png")) return false;
        bool es = Localization::isSpanish();
        this->setTitle(es ? "Pistas extra" : "Extra tracks");
        auto size = m_mainLayer->getContentSize();
        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        m_mainLayer->addChild(menu, 10);

        float y = size.height - 48.f;
        for (int i = 0; i < 3; ++i) {
            auto key = std::format("extra{}-", i + 1);
            auto label = CCLabelBMFont::create("-", "bigFont.fnt");
            label->setAnchorPoint({ 0.f, 0.5f });
            label->setPosition({ 18.f, y });
            m_mainLayer->addChild(label);
            m_name[i] = label;
            refreshName(i);

            auto appBtn = CCMenuItemSpriteExtra::create(ButtonSprite::create("EXE"), this, menu_selector(ExtraMixerPopup::onPickApp));
            appBtn->setScale(0.5f);
            appBtn->m_baseScale = 0.5f;
            appBtn->setTag(i);
            appBtn->setPosition({ 252.f, y });
            menu->addChild(appBtn);

            m_status[i] = CCLabelBMFont::create("-", "chatFont.fnt");
            m_status[i]->setScale(0.55f);
            m_status[i]->setPosition({ 200.f, y });
            m_mainLayer->addChild(m_status[i]);

            auto toggle = CCMenuItemSpriteExtra::create(ButtonSprite::create("I/O"), this, menu_selector(ExtraMixerPopup::onToggle));
            toggle->setScale(0.5f);
            toggle->m_baseScale = 0.5f;
            toggle->setTag(i);
            toggle->setPosition({ size.width - 30.f, y });
            menu->addChild(toggle);

            auto meterBg = CCLayerColor::create({ 0, 0, 0, 170 }, 200.f, 4.f);
            meterBg->setPosition({ 18.f, y - 16.f });
            m_mainLayer->addChild(meterBg);
            m_meter[i] = CCLayerColor::create({ 255, 190, 80, 255 }, 200.f, 4.f);
            m_meter[i]->ignoreAnchorPointForPosition(false);
            m_meter[i]->setAnchorPoint({ 0.f, 0.f });
            m_meter[i]->setPosition({ 18.f, y - 16.f });
            m_meter[i]->setScaleX(0.01f);
            m_mainLayer->addChild(m_meter[i], 1);

            float vol = static_cast<float>(Mod::get()->getSettingValue<double>(key + "volume"));
            auto handler = i == 0 ? menu_selector(ExtraMixerPopup::onVolume<0>)
                         : i == 1 ? menu_selector(ExtraMixerPopup::onVolume<1>)
                                  : menu_selector(ExtraMixerPopup::onVolume<2>);
            auto slider = Slider::create(this, handler, 0.7f);
            slider->setValue(vol / 5.0f);
            slider->setPosition({ 118.f, y - 30.f });
            m_mainLayer->addChild(slider);

            m_volLabel[i] = CCLabelBMFont::create(std::format("{:.2f}x", vol).c_str(), "bigFont.fnt");
            m_volLabel[i]->setScale(0.3f);
            m_volLabel[i]->setPosition({ 254.f, y - 30.f });
            m_mainLayer->addChild(m_volLabel[i]);
            y -= 58.f;
        }
        this->schedule(schedule_selector(ExtraMixerPopup::tick), 0.06f);
        this->tick(0.f);
        return true;
    }

    void refreshName(int i) {
        auto key = std::format("extra{}-", i + 1);
        auto name = Mod::get()->getSettingValue<std::string>(key + "name");
        if (name.empty()) name = ExtraAudioTrack::exeFileName(Mod::get()->getSettingValue<std::string>(key + "process"));
        if (name.empty()) name = Localization::isSpanish() ? "(elegi con EXE)" : "(pick with EXE)";
        if (name == m_lastName[i]) return; // unchanged: avoid re-layout every tick
        m_lastName[i] = name;
        m_name[i]->setString(name.c_str());
        m_name[i]->limitLabelWidth(130.f, 0.35f, 0.1f);
    }

    // Choose the program with the Windows file dialog. Only the file name is matched, so app updates don't break it.
    void onPickApp(CCObject* sender) {
        int i = static_cast<CCNode*>(sender)->getTag();
        ExtraAudioTrack::pickExe(GetActiveWindow(), [i](std::string path) {
            Loader::get()->queueInMainThread([i, path]() {
                Mod::get()->setSettingValue<std::string>(std::format("extra{}-process", i + 1), path);
                Notification::create(ExtraAudioTrack::exeFileName(path) + " - " + Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
            });
        });
    }

    template <int I>
    void onVolume(CCObject* sender) {
        float v = std::clamp(static_cast<SliderThumb*>(sender)->getValue() * 5.0f, 0.0f, 5.0f);
        Mod::get()->setSettingValue<double>(std::format("extra{}-volume", I + 1), v);
        SettingsCache::get().extraVolume[I].store(v, std::memory_order_relaxed);
        if (m_volLabel[I]) m_volLabel[I]->setString(std::format("{:.2f}x", v).c_str());
    }

    void onToggle(CCObject* sender) {
        static char const* const kEnabledKeys[3] = { "extra1-enabled", "extra2-enabled", "extra3-enabled" };
        auto key = kEnabledKeys[std::clamp(static_cast<CCNode*>(sender)->getTag(), 0, 2)];
        Mod::get()->setSettingValue<bool>(key, !Mod::get()->getSettingValue<bool>(key));
        Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
    }

    void tick(float) {
        auto& rec = RecorderManager::get();
        bool es = Localization::isSpanish();
        static char const* const kEnabledKeys[3] = { "extra1-enabled", "extra2-enabled", "extra3-enabled" };
        for (int i = 0; i < 3; ++i) {
            if (!m_status[i]) continue;
            refreshName(i);
            bool live = rec.isActive() && rec.extraTrackActive(i);
            bool attached = live && rec.extraTrack(i).isAttached();
            bool enabled = Mod::get()->getSettingValue<bool>(kEnabledKeys[i]);
            char const* text = !enabled ? "OFF"
                : attached ? (es ? "capturando" : "capturing")
                : live ? (es ? "esperando la app" : "waiting for app")
                : rec.isActive() ? (es ? "sin iniciar" : "not started")
                : (es ? "sin grabar" : "not recording");
            std::string shown = text;
            if (live && !attached && enabled) {
                auto const& t = rec.extraTrack(i);
                if (t.errorStage() == 1) shown = es ? "app cerrada" : "app not running";
                else if (t.errorStage() > 1) shown = std::format("error {} {:08X}", t.errorStage(), t.errorCode());
            }
            if (shown != m_lastStatus[i]) {
                m_lastStatus[i] = std::move(shown);
                m_status[i]->setString(m_lastStatus[i].c_str());
            }
            m_meter[i]->setScaleX(live ? std::clamp(rec.extraTrack(i).peak(), 0.01f, 1.0f) : 0.01f);
        }
    }

public:
    static ExtraMixerPopup* create() {
        auto ret = new ExtraMixerPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

static int estimateReplayRamMB(int seconds) {
    return shadowrec::currentReplayEstimatedMB(seconds);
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
    if (!Popup::init(484.f, 326.f, "GJ_square01.png")) return false;
    if (!m_mainLayer) return false;
    this->setTitle(Localization::tr("title").c_str());

    m_contentContainer = CCNode::create();
    if (!m_contentContainer) return false;
    m_contentContainer->setContentSize(m_mainLayer->getContentSize());
    m_contentContainer->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(m_contentContainer, 5);

    rebuildUI();
    this->schedule(schedule_selector(ShadowRecPopup::updateUI), 0.06f);
    return true;
}

void ShadowRecPopup::onClose(CCObject* sender) {
    SettingsCache::get().isBindingHotkey.store(false, std::memory_order_relaxed);
    Popup::onClose(sender);
}

void ShadowRecPopup::rebuildUI() {
    if (!m_contentContainer) return;
    m_contentContainer->removeAllChildrenWithCleanup(true);
    m_listeningHotkeySlot = 0;
    m_heldModifierMask = 0;
    m_statusTick = 0;
    m_lastStatusText.clear();
    m_lastRecActive = RecorderManager::get().isActive();
    m_gameMutePill = nullptr;
    SettingsCache::get().isBindingHotkey.store(false, std::memory_order_relaxed);
    m_gameSlider = nullptr;
    m_micSlider = nullptr;
    m_extraBtn = nullptr;
    m_extraLbl = nullptr;
    m_gameVolInput = nullptr;
    m_micVolInput = nullptr;

    this->setTitle(Localization::tr("title"));

    auto winSize = m_mainLayer->getContentSize();
    float cx = winSize.width / 2.f;

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_contentContainer->addChild(menu, 20);

    // 1-Click Recommended Defaults button (Top-Left)
    auto resetPill = createPill({ 48.f, 17.f }, NativeTheme::PillNeutral, 235);
    auto resetLbl = CCLabelBMFont::create(Localization::tr("reset_btn").c_str(), "bigFont.fnt");
    resetLbl->setScale(0.21f / 0.35f);
    resetLbl->setColor(NativeTheme::TextGold);
    resetLbl->setPosition(resetPill->getContentSize() / 2.f);
    resetPill->addChild(resetLbl);
    auto resetBtn = CCMenuItemSpriteExtra::create(resetPill, this, menu_selector(ShadowRecPopup::onResetRecommended));
    resetBtn->setPosition({ 52.f, winSize.height - 19.f });
    menu->addChild(resetBtn);

    // 1-Click Demonlist / Raw Footage Preset (MKV + Direct + 1 Mixed Track + Save on Exit)
    auto* rawMod = Mod::get();
    bool rawActive = !rawMod->getSettingValue<bool>("replay-buffer-mode")
        && rawMod->getSettingValue<std::string>("container-format") == "mkv"
        && rawMod->getSettingValue<std::string>("audio-tracks") == "1 Track (Mixed)"
        && rawMod->getSettingValue<bool>("save-on-exit");
    auto listPill = createPill({ 54.f, 17.f }, rawActive ? NativeTheme::PillActive : NativeTheme::PillDanger, 235);
    auto listLbl = CCLabelBMFont::create(Localization::isSpanish() ? "MODO RAW" : "RAW LIST", "bigFont.fnt");
    listLbl->setScale(0.19f / 0.35f);
    listLbl->setColor(NativeTheme::TextWhite);
    listLbl->setPosition(listPill->getContentSize() / 2.f);
    listPill->addChild(listLbl);
    auto listBtn = CCMenuItemSpriteExtra::create(listPill, this, menu_selector(ShadowRecPopup::onApplyListMode));
    listBtn->setPosition({ 106.f, winSize.height - 19.f });
    menu->addChild(listBtn);

    // Quick Tutorial / Guide button (Top-Right, next to ESP/ENG)
    auto guidePill = createPill({ 44.f, 17.f }, NativeTheme::PillActive, 235);
    auto guideLbl = CCLabelBMFont::create(Localization::tr("guide_btn").c_str(), "bigFont.fnt");
    guideLbl->setScale(0.22f / 0.35f);
    guideLbl->setColor(NativeTheme::TextWhite);
    guideLbl->setPosition(guidePill->getContentSize() / 2.f);
    guidePill->addChild(guideLbl);
    auto guideBtn = CCMenuItemSpriteExtra::create(guidePill, this, menu_selector(ShadowRecPopup::onOpenGuide));
    guideBtn->setPosition({ winSize.width - 96.f, winSize.height - 19.f });
    menu->addChild(guideBtn);

    // Language Switcher (ESP / ENG - ASCII-safe for bigFont.fnt)
    auto langPill = createPill({ 44.f, 17.f }, NativeTheme::PillBlue, 235);
    auto langLbl = CCLabelBMFont::create(Localization::tr("lang_btn").c_str(), "bigFont.fnt");
    langLbl->setScale(0.24f / 0.35f);
    langLbl->setColor(NativeTheme::TextWhite);
    langLbl->setPosition(langPill->getContentSize() / 2.f);
    langPill->addChild(langLbl);
    auto langBtn = CCMenuItemSpriteExtra::create(langPill, this, menu_selector(ShadowRecPopup::onToggleLanguage));
    langBtn->setPosition({ winSize.width - 46.f, winSize.height - 19.f });
    menu->addChild(langBtn);

    // ================= TOP STATUS BAR (Rec Status + FFmpeg Status Badge) =================
    m_statusBanner = createCard({ cx, winSize.height - 47.f }, { 454.f, 24.f }, NativeTheme::CardInner, 220);
    m_contentContainer->addChild(m_statusBanner, 2);

    m_statusLabel = CCLabelBMFont::create(Localization::tr("status_idle").c_str(), "bigFont.fnt");
    m_statusLabel->setScale(0.24f);
    m_statusLabel->setAnchorPoint({ 0.f, 0.5f });
    m_statusLabel->setColor(NativeTheme::TextWhite);
    m_statusLabel->setPosition({ 24.f, winSize.height - 47.f });
    m_contentContainer->addChild(m_statusLabel, 5);

    auto ffTitleLbl = CCLabelBMFont::create(Localization::tr("ffmpeg_status_lbl").c_str(), "bigFont.fnt");
    ffTitleLbl->setScale(0.21f);
    ffTitleLbl->setAnchorPoint({ 1.f, 0.5f });
    ffTitleLbl->setColor(NativeTheme::TextSoft);
    ffTitleLbl->setPosition({ winSize.width - 102.f, winSize.height - 47.f });
    m_contentContainer->addChild(ffTitleLbl, 5);

    bool ffOk = RecorderManager::get().isFFmpegAvailable();
    m_lastFfmpegInstalled = ffOk;
    m_ffmpegBadgePill = createPill({ 76.f, 15.f }, ffOk ? NativeTheme::PillActive : NativeTheme::PillDanger, 245);
    m_ffmpegBadgePill->setPosition({ winSize.width - 60.f, winSize.height - 47.f });
    m_contentContainer->addChild(m_ffmpegBadgePill, 5);

    m_ffmpegBadgeLabel = CCLabelBMFont::create(
        Localization::tr(ffOk ? "ffmpeg_installed" : "ffmpeg_not_installed").c_str(),
        "bigFont.fnt"
    );
    m_ffmpegBadgeLabel->setScale(0.20f / 0.35f);
    m_ffmpegBadgeLabel->setColor(NativeTheme::TextWhite);
    m_ffmpegBadgeLabel->setPosition(m_ffmpegBadgePill->getContentSize() / 2.f);
    m_ffmpegBadgePill->addChild(m_ffmpegBadgeLabel);

    // ================= LEFT CARD: AUDIO MIXER =================
    float leftCx = 126.f;
    auto leftCard = createCard({ leftCx, 152.f }, { 222.f, 202.f }, NativeTheme::CardDark, 195);
    m_contentContainer->addChild(leftCard, 2);

    auto mixerTitle = CCLabelBMFont::create(Localization::tr("audio_mixer").c_str(), "goldFont.fnt");
    mixerTitle->limitLabelWidth(128.f, 0.46f, 0.2f);
    mixerTitle->setAnchorPoint({ 0.f, 0.5f });
    mixerTitle->setPosition({ 24.f, 241.f });
    m_contentContainer->addChild(mixerTitle, 5);
    createHelpButton({ 225.f, 241.f }, menu_selector(ShadowRecPopup::onHelpMixer), menu);

    // Always visible; the label shows how many per-application tracks are enabled
    auto exPill = createPill({ 54.f, 15.f }, NativeTheme::PillBlue, 235);
    m_extraLbl = CCLabelBMFont::create("+0", "bigFont.fnt");
    m_extraLbl->setPosition(exPill->getContentSize() / 2.f);
    exPill->addChild(m_extraLbl);
    m_extraBtn = CCMenuItemSpriteExtra::create(exPill, this, menu_selector(ShadowRecPopup::onOpenExtraMixer));
    m_extraBtn->setPosition({ 183.f, 241.f });
    menu->addChild(m_extraBtn);
    m_lastExtraCount = -1;
    refreshExtraButton();

    // Microphone Device Selector
    auto micBox = createCard({ leftCx, 217.f }, { 206.f, 20.f }, NativeTheme::CardInner, 215);
    m_contentContainer->addChild(micBox, 3);

    m_mics = AudioCapture::get().getAvailableMicrophones();
    if (m_mics.empty()) {
        m_mics.push_back({ -1, Localization::tr("win_default") });
    }
    int currentIdx = static_cast<int>(Mod::get()->getSettingValue<int64_t>("mic-device-index"));
    m_micListPos = 0;
    for (size_t i = 0; i < m_mics.size(); ++i) {
        if (m_mics[i].index == currentIdx) { m_micListPos = static_cast<int>(i); break; }
    }

    std::string shortMic = m_mics[m_micListPos].name;
    if (shortMic.size() > 24) shortMic = shortMic.substr(0, 22) + "..";
    m_micLabel = CCLabelBMFont::create(shortMic.c_str(), "chatFont.fnt");
    m_micLabel->setScale(0.64f);
    m_micLabel->setColor(NativeTheme::TextWhite);
    m_micLabel->setPosition({ leftCx, 217.f });
    m_contentContainer->addChild(m_micLabel, 5);

    auto prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    prevSpr->setScale(0.34f);
    auto prevBtn = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(ShadowRecPopup::onPrevMic));
    prevBtn->setPosition({ 32.f, 217.f });
    menu->addChild(prevBtn);

    auto nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
    nextSpr->setFlipX(true);
    nextSpr->setScale(0.34f);
    auto nextBtn = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(ShadowRecPopup::onNextMic));
    nextBtn->setPosition({ 220.f, 217.f });
    menu->addChild(nextBtn);

    // ---- Track 1 (Game Audio, 0% - 400%) ----
    auto t1Card = createCard({ leftCx, 177.f }, { 206.f, 52.f }, NativeTheme::CardInner, 205);
    m_contentContainer->addChild(t1Card, 3);

    float gVol = std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("game-volume")), 0.0f, 5.0f);
    int gPct = static_cast<int>(std::round(gVol * 100.0f));

    auto gameLbl = CCLabelBMFont::create(Localization::tr("track1_lbl").c_str(), "bigFont.fnt");
    gameLbl->setScale(0.26f);
    gameLbl->setColor(NativeTheme::TextWhite);
    gameLbl->setAnchorPoint({ 0.f, 0.5f });
    gameLbl->setPosition({ 30.f, 192.f });
    m_contentContainer->addChild(gameLbl, 5);

    bool gameMuted = (gVol <= 0.001f);
    m_gameMutePill = createPill({ 34.f, 13.f }, gameMuted ? NativeTheme::PillDanger : NativeTheme::PillActive, 235);
    auto gMutePill = m_gameMutePill;
    m_gameMuteLabel = CCLabelBMFont::create(Localization::tr(gameMuted ? "mute_off" : "mute_on").c_str(), "bigFont.fnt");
    m_gameMuteLabel->setScale(0.18f / 0.35f);
    m_gameMuteLabel->setColor(NativeTheme::TextWhite);
    m_gameMuteLabel->setPosition(gMutePill->getContentSize() / 2.f);
    gMutePill->addChild(m_gameMuteLabel);
    auto gMuteBtn = CCMenuItemSpriteExtra::create(gMutePill, this, menu_selector(ShadowRecPopup::onToggleGameMute));
    gMuteBtn->setPosition({ 151.f, 192.f });
    menu->addChild(gMuteBtn);

    m_gameVolInput = TextInput::create(46.f, "100");
    m_gameVolInput->setScale(0.50f);
    m_gameVolInput->setFilter("0123456789");
    m_gameVolInput->setMaxCharCount(3);
    m_gameVolInput->setString(std::to_string(gPct));
    m_gameVolInput->setCallback([this](std::string const& str) { this->onGameVolTextChanged(str); });
    m_gameVolInput->setPosition({ 195.f, 192.f });
    m_contentContainer->addChild(m_gameVolInput, 18);

    auto gPctSign = CCLabelBMFont::create("%", "bigFont.fnt");
    gPctSign->setScale(0.24f);
    gPctSign->setColor(NativeTheme::TextSoft);
    gPctSign->setPosition({ 217.f, 192.f });
    m_contentContainer->addChild(gPctSign, 5);

    auto gMeterBg = CCLayerColor::create({ 0, 0, 0, 170 }, 192.f, 4.f);
    gMeterBg->setPosition({ 30.f, 177.f });
    m_contentContainer->addChild(gMeterBg, 4);

    m_gameMeterFill = CCLayerColor::create({ 90, 210, 255, 255 }, 192.f, 4.f);
    m_gameMeterFill->setAnchorPoint({ 0.f, 0.f });
    m_gameMeterFill->setPosition({ 30.f, 177.f });
    m_gameMeterFill->setScaleX(0.01f);
    m_contentContainer->addChild(m_gameMeterFill, 5);

    m_gameSlider = Slider::create(this, menu_selector(ShadowRecPopup::onGameSliderChanged), 0.68f);
    m_gameSlider->setValue(gVol / 5.0f);
    m_gameSlider->setPosition({ leftCx, 163.f });
    m_contentContainer->addChild(m_gameSlider, 18);

    // ---- Track 2 (Mic Audio, 0% - 400%) ----
    auto t2Card = createCard({ leftCx, 120.f }, { 206.f, 52.f }, NativeTheme::CardInner, 205);
    m_contentContainer->addChild(t2Card, 3);

    float mVol = std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("mic-volume")), 0.0f, 5.0f);
    int mPct = static_cast<int>(std::round(mVol * 100.0f));

    auto micLbl = CCLabelBMFont::create(Localization::tr("track2_lbl").c_str(), "bigFont.fnt");
    micLbl->setScale(0.26f);
    micLbl->setColor(NativeTheme::TextWhite);
    micLbl->setAnchorPoint({ 0.f, 0.5f });
    micLbl->setPosition({ 30.f, 135.f });
    m_contentContainer->addChild(micLbl, 5);

    m_micVolInput = TextInput::create(46.f, "100");
    m_micVolInput->setScale(0.50f);
    m_micVolInput->setFilter("0123456789");
    m_micVolInput->setMaxCharCount(3);
    m_micVolInput->setString(std::to_string(mPct));
    m_micVolInput->setCallback([this](std::string const& str) { this->onMicVolTextChanged(str); });
    m_micVolInput->setPosition({ 195.f, 135.f });
    m_contentContainer->addChild(m_micVolInput, 18);

    auto mPctSign = CCLabelBMFont::create("%", "bigFont.fnt");
    mPctSign->setScale(0.24f);
    mPctSign->setColor(NativeTheme::TextSoft);
    mPctSign->setPosition({ 217.f, 135.f });
    m_contentContainer->addChild(mPctSign, 5);

    auto mMeterBg = CCLayerColor::create({ 0, 0, 0, 170 }, 192.f, 4.f);
    mMeterBg->setPosition({ 30.f, 120.f });
    m_contentContainer->addChild(mMeterBg, 4);

    m_micMeterFill = CCLayerColor::create({ 80, 235, 115, 255 }, 192.f, 4.f);
    m_micMeterFill->setAnchorPoint({ 0.f, 0.f });
    m_micMeterFill->setPosition({ 30.f, 120.f });
    m_micMeterFill->setScaleX(0.01f);
    m_contentContainer->addChild(m_micMeterFill, 5);

    m_micSlider = Slider::create(this, menu_selector(ShadowRecPopup::onMicSliderChanged), 0.68f);
    m_micSlider->setValue(mVol / 5.0f);
    m_micSlider->setPosition({ leftCx, 106.f });
    m_contentContainer->addChild(m_micSlider, 18);

    // ---- Bottom Mixer Buttons (Mic Mute | 2/1 Audio Tracks | Noise Gate) ----
    bool micOn = Mod::get()->getSettingValue<bool>("record-mic");
    auto mutePill = createPill({ 68.f, 22.f }, micOn ? NativeTheme::PillActive : NativeTheme::PillDanger, 240);
    m_micMuteLabel = CCLabelBMFont::create(Localization::tr(micOn ? "mic_toggle_on" : "mic_toggle_off").c_str(), "bigFont.fnt");
    m_micMuteLabel->setScale(0.21f / 0.35f);
    m_micMuteLabel->setColor(NativeTheme::TextWhite);
    m_micMuteLabel->setPosition(mutePill->getContentSize() / 2.f);
    mutePill->addChild(m_micMuteLabel);
    auto muteBtn = CCMenuItemSpriteExtra::create(mutePill, this, menu_selector(ShadowRecPopup::onToggleMicMute));
    muteBtn->setPosition({ 59.f, 70.f });
    menu->addChild(muteBtn);

    const int trackCount = effectiveAudioTrackCount();
    bool twoTracks = trackCount > 1;
    auto tracksPill = createPill({ 66.f, 22.f }, twoTracks ? NativeTheme::PillBlue : NativeTheme::PillNeutral, 235);
    bool es = Localization::isSpanish();
    std::string tracksText = std::format("{} {}", trackCount, trackCount == 1 ? (es ? "Pista" : "Track") : (es ? "Pistas" : "Tracks"));
    m_tracksLabel = CCLabelBMFont::create(tracksText.c_str(), "bigFont.fnt");
    m_tracksLabel->setScale(0.21f / 0.35f);
    m_tracksLabel->setColor(NativeTheme::TextWhite);
    m_tracksLabel->setPosition(tracksPill->getContentSize() / 2.f);
    tracksPill->addChild(m_tracksLabel);
    auto tracksBtn = CCMenuItemSpriteExtra::create(tracksPill, this, menu_selector(ShadowRecPopup::onToggleAudioTracks));
    tracksBtn->setPosition({ 129.f, 70.f });
    menu->addChild(tracksBtn);

    double gateVal = Mod::get()->getSettingValue<double>("mic-noise-gate");
    auto gatePill = createPill({ 62.f, 22.f }, NativeTheme::PillNeutral, 235);
    m_gateLabel = CCLabelBMFont::create(std::format("{} {:.2f}", Localization::tr("gate_lbl"), gateVal).c_str(), "bigFont.fnt");
    m_gateLabel->setScale(0.19f / 0.35f);
    m_gateLabel->setColor(NativeTheme::TextWhite);
    m_gateLabel->setPosition(gatePill->getContentSize() / 2.f);
    gatePill->addChild(m_gateLabel);
    auto gateBtn = CCMenuItemSpriteExtra::create(gatePill, this, menu_selector(ShadowRecPopup::onCycleNoiseGate));
    gateBtn->setPosition({ 196.f, 70.f });
    menu->addChild(gateBtn);

    // ================= RIGHT TOP CARD: CAPTURE PROFILE =================
    float rightCx = 357.f;
    auto rightTopCard = createCard({ rightCx, 193.f }, { 224.f, 122.f }, NativeTheme::CardDark, 195);
    m_contentContainer->addChild(rightTopCard, 2);

    auto modeTitle = CCLabelBMFont::create(Localization::tr("capture_profile").c_str(), "goldFont.fnt");
    modeTitle->setScale(0.44f);
    modeTitle->setAnchorPoint({ 0.f, 0.5f });
    modeTitle->setPosition({ 253.f, 244.f });
    m_contentContainer->addChild(modeTitle, 5);
    createHelpButton({ 456.f, 244.f }, menu_selector(ShadowRecPopup::onHelpScope), menu);

    // Row 1: Recording Scope
    auto scopeVal = Mod::get()->getSettingValue<std::string>("record-scope");
    auto scopeLbl = CCLabelBMFont::create(Localization::tr("scope_lbl").c_str(), "chatFont.fnt");
    scopeLbl->setScale(0.62f);
    scopeLbl->setColor(NativeTheme::TextSoft);
    scopeLbl->setAnchorPoint({ 0.f, 0.5f });
    scopeLbl->setPosition({ 253.f, 224.f });
    m_contentContainer->addChild(scopeLbl, 5);

    auto scopePill = createPill({ 142.f, 15.f }, NativeTheme::PillBlue, 235);
    m_scopeLabel = CCLabelBMFont::create(Localization::translateScopeValue(scopeVal).c_str(), "bigFont.fnt");
    m_scopeLabel->setScale(0.22f / 0.35f);
    m_scopeLabel->setColor(NativeTheme::TextWhite);
    m_scopeLabel->setPosition(scopePill->getContentSize() / 2.f);
    scopePill->addChild(m_scopeLabel);
    auto scopeBtn = CCMenuItemSpriteExtra::create(scopePill, this, menu_selector(ShadowRecPopup::onCycleScope));
    scopeBtn->setPosition({ 391.f, 224.f });
    menu->addChild(scopeBtn);

    // Row 2: Capture Mode + Help ?
    auto modeRowLbl = CCLabelBMFont::create(Localization::tr("mode_lbl").c_str(), "chatFont.fnt");
    modeRowLbl->setScale(0.62f);
    modeRowLbl->setColor(NativeTheme::TextSoft);
    modeRowLbl->setAnchorPoint({ 0.f, 0.5f });
    modeRowLbl->setPosition({ 253.f, 206.f });
    m_contentContainer->addChild(modeRowLbl, 5);

    bool isReplay = Mod::get()->getSettingValue<bool>("replay-buffer-mode");
    auto repPill = createPill({ 122.f, 15.f }, isReplay ? NativeTheme::PillBlue : NativeTheme::PillNeutral, 235);
    m_replayLabel = CCLabelBMFont::create(Localization::tr(isReplay ? "mode_replay" : "mode_direct").c_str(), "bigFont.fnt");
    m_replayLabel->setScale(0.22f / 0.35f);
    m_replayLabel->setColor(NativeTheme::TextWhite);
    m_replayLabel->setPosition(repPill->getContentSize() / 2.f);
    repPill->addChild(m_replayLabel);
    auto repBtn = CCMenuItemSpriteExtra::create(repPill, this, menu_selector(ShadowRecPopup::onToggleReplayMode));
    repBtn->setPosition({ 381.f, 206.f });
    menu->addChild(repBtn);

    createHelpButton({ 456.f, 206.f }, menu_selector(ShadowRecPopup::onHelpMode), menu);

    // Row 3: Auto-Record on Enter + Help ?
    bool autoEnter = Mod::get()->getSettingValue<bool>("auto-record-on-enter");
    auto enterPill = createPill({ 188.f, 14.f }, autoEnter ? NativeTheme::PillActive : NativeTheme::PillNeutral, 235);
    m_autoEnterLabel = CCLabelBMFont::create(Localization::tr(autoEnter ? "auto_enter_on" : "auto_enter_off").c_str(), "bigFont.fnt");
    m_autoEnterLabel->setScale(0.20f / 0.35f);
    m_autoEnterLabel->setColor(NativeTheme::TextWhite);
    m_autoEnterLabel->setPosition(enterPill->getContentSize() / 2.f);
    enterPill->addChild(m_autoEnterLabel);
    auto enterBtn = CCMenuItemSpriteExtra::create(enterPill, this, menu_selector(ShadowRecPopup::onToggleAutoEnter));
    enterBtn->setPosition({ 347.f, 188.f });
    menu->addChild(enterBtn);

    createHelpButton({ 456.f, 188.f }, menu_selector(ShadowRecPopup::onHelpLifecycle), menu);

    // Row 4: Save on Level Exit
    bool saveExit = Mod::get()->getSettingValue<bool>("save-on-exit");
    auto exitPill = createPill({ 188.f, 14.f }, saveExit ? NativeTheme::PillActive : NativeTheme::PillNeutral, 235);
    m_saveExitLabel = CCLabelBMFont::create(Localization::tr(saveExit ? "save_exit_on" : "save_exit_off").c_str(), "bigFont.fnt");
    m_saveExitLabel->setScale(0.20f / 0.35f);
    m_saveExitLabel->setColor(NativeTheme::TextWhite);
    m_saveExitLabel->setPosition(exitPill->getContentSize() / 2.f);
    exitPill->addChild(m_saveExitLabel);
    auto exitBtn = CCMenuItemSpriteExtra::create(exitPill, this, menu_selector(ShadowRecPopup::onToggleSaveExit));
    exitBtn->setPosition({ 347.f, 172.f });
    menu->addChild(exitBtn);

    // Row 5: Auto-Replay on GD Launch
    bool autoLaunch = Mod::get()->getSettingValue<bool>("auto-replay-on-launch");
    auto launchPill = createPill({ 188.f, 14.f }, autoLaunch ? NativeTheme::PillActive : NativeTheme::PillNeutral, 235);
    m_autoLaunchLabel = CCLabelBMFont::create(Localization::tr(autoLaunch ? "auto_launch_on" : "auto_launch_off").c_str(), "bigFont.fnt");
    m_autoLaunchLabel->setScale(0.19f / 0.35f);
    m_autoLaunchLabel->setColor(NativeTheme::TextWhite);
    m_autoLaunchLabel->setPosition(launchPill->getContentSize() / 2.f);
    launchPill->addChild(m_autoLaunchLabel);
    auto launchBtn = CCMenuItemSpriteExtra::create(launchPill, this, menu_selector(ShadowRecPopup::onToggleAutoLaunchReplay));
    launchBtn->setPosition({ 347.f, 156.f });
    menu->addChild(launchBtn);

    // Row 6: Quick Toggle (Practice Mode)
    bool pracOn = Mod::get()->getSettingValue<bool>("record-practice");
    auto pracPill = createPill({ 188.f, 14.f }, pracOn ? NativeTheme::PillActive : NativeTheme::PillNeutral, 235);
    m_pracLabel = CCLabelBMFont::create(Localization::tr(pracOn ? "prac_on" : "prac_off").c_str(), "bigFont.fnt");
    m_pracLabel->setScale(0.19f / 0.35f);
    m_pracLabel->setColor(NativeTheme::TextWhite);
    m_pracLabel->setPosition(pracPill->getContentSize() / 2.f);
    pracPill->addChild(m_pracLabel);
    auto pracBtn = CCMenuItemSpriteExtra::create(pracPill, this, menu_selector(ShadowRecPopup::onTogglePracticeRec));
    pracBtn->setPosition({ 347.f, 140.f });
    menu->addChild(pracBtn);

    // ================= RIGHT BOTTOM CARD: HOTKEYS & VIDEO =================
    auto rightBotCard = createCard({ rightCx, 88.f }, { 224.f, 80.f }, NativeTheme::CardDark, 195);
    m_contentContainer->addChild(rightBotCard, 2);

    auto hkTitle = CCLabelBMFont::create(Localization::tr("hotkeys_title").c_str(), "goldFont.fnt");
    hkTitle->setScale(0.40f);
    hkTitle->setAnchorPoint({ 0.f, 0.5f });
    hkTitle->setPosition({ 253.f, 117.f });
    m_contentContainer->addChild(hkTitle, 5);

    auto curRes = Mod::get()->getSettingValue<std::string>("resolution");
    std::string shortRes = (curRes == "1920x1080") ? "1080p" : ((curRes == "1280x720") ? "720p" : ((curRes == "852x480" || curRes == "854x480") ? "480p" : "Native"));
    auto resPill = createPill({ 48.f, 14.f }, NativeTheme::PillBlue, 235);
    m_resBtnLabel = CCLabelBMFont::create(shortRes.c_str(), "bigFont.fnt");
    m_resBtnLabel->setScale(0.19f / 0.35f);
    m_resBtnLabel->setColor(NativeTheme::TextWhite);
    m_resBtnLabel->setPosition(resPill->getContentSize() / 2.f);
    resPill->addChild(m_resBtnLabel);
    auto resBtn = CCMenuItemSpriteExtra::create(resPill, this, menu_selector(ShadowRecPopup::onCycleResolution));
    resBtn->setPosition({ 415.f, 117.f });
    menu->addChild(resBtn);

    createHelpButton({ 456.f, 117.f }, menu_selector(ShadowRecPopup::onHelpHotkeys), menu);

    // Row 1: Save Clip Combo + Replay Seconds
    auto saveHkLbl = CCLabelBMFont::create(Localization::tr("hk_save_lbl").c_str(), "chatFont.fnt");
    saveHkLbl->setScale(0.60f);
    saveHkLbl->setColor(NativeTheme::TextSoft);
    saveHkLbl->setAnchorPoint({ 0.f, 0.5f });
    saveHkLbl->setPosition({ 253.f, 99.f });
    m_contentContainer->addChild(saveHkLbl, 5);

    std::string curSaveCombo = Mod::get()->getSettingValue<std::string>("save-hotkey-combo");
    auto saveHkPill = createPill({ 74.f, 15.f }, NativeTheme::PillNeutral, 235);
    m_saveHkBtnLabel = CCLabelBMFont::create(curSaveCombo.c_str(), "bigFont.fnt");
    m_saveHkBtnLabel->setScale(0.21f / 0.35f);
    m_saveHkBtnLabel->setColor(NativeTheme::TextGold);
    m_saveHkBtnLabel->setPosition(saveHkPill->getContentSize() / 2.f);
    saveHkPill->addChild(m_saveHkBtnLabel);
    auto saveHkBtn = CCMenuItemSpriteExtra::create(saveHkPill, this, menu_selector(ShadowRecPopup::onBindSaveHotkey));
    saveHkBtn->setPosition({ 366.f, 99.f });
    menu->addChild(saveHkBtn);

    int curRepSec = static_cast<int>(Mod::get()->getSettingValue<int64_t>("replay-seconds"));
    int estRamMB = estimateReplayRamMB(curRepSec);
    auto repSecPill = createPill({ 56.f, 15.f }, NativeTheme::PillBlue, 235);
    m_repSecBtnLabel = CCLabelBMFont::create(std::format("{}s ~{}M", curRepSec, estRamMB).c_str(), "bigFont.fnt");
    m_repSecBtnLabel->setScale(0.16f / 0.35f);
    m_repSecBtnLabel->setColor(NativeTheme::TextWhite);
    m_repSecBtnLabel->setPosition(repSecPill->getContentSize() / 2.f);
    repSecPill->addChild(m_repSecBtnLabel);
    auto repSecBtn = CCMenuItemSpriteExtra::create(repSecPill, this, menu_selector(ShadowRecPopup::onCycleReplaySec));
    repSecBtn->setPosition({ 435.f, 99.f });
    menu->addChild(repSecBtn);

    // Row 2: Start/Stop Recording Combo + FPS Pill
    auto recHkLbl = CCLabelBMFont::create(Localization::tr("hk_rec_lbl").c_str(), "chatFont.fnt");
    recHkLbl->setScale(0.60f);
    recHkLbl->setColor(NativeTheme::TextSoft);
    recHkLbl->setAnchorPoint({ 0.f, 0.5f });
    recHkLbl->setPosition({ 253.f, 80.f });
    m_contentContainer->addChild(recHkLbl, 5);

    std::string curRecCombo = Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo");
    auto recHkPill = createPill({ 74.f, 15.f }, NativeTheme::PillNeutral, 235);
    m_recHkBtnLabel = CCLabelBMFont::create(curRecCombo.c_str(), "bigFont.fnt");
    m_recHkBtnLabel->setScale(0.21f / 0.35f);
    m_recHkBtnLabel->setColor(NativeTheme::TextGold);
    m_recHkBtnLabel->setPosition(recHkPill->getContentSize() / 2.f);
    recHkPill->addChild(m_recHkBtnLabel);
    auto recHkBtn = CCMenuItemSpriteExtra::create(recHkPill, this, menu_selector(ShadowRecPopup::onBindRecHotkey));
    recHkBtn->setPosition({ 366.f, 80.f });
    menu->addChild(recHkBtn);

    int curFps = static_cast<int>(Mod::get()->getSettingValue<int64_t>("fps"));
    auto fpsPill = createPill({ 52.f, 15.f }, NativeTheme::PillBlue, 235);
    m_fpsBtnLabel = CCLabelBMFont::create(std::format("{} FPS", curFps).c_str(), "bigFont.fnt");
    m_fpsBtnLabel->setScale(0.20f / 0.35f);
    m_fpsBtnLabel->setColor(NativeTheme::TextWhite);
    m_fpsBtnLabel->setPosition(fpsPill->getContentSize() / 2.f);
    fpsPill->addChild(m_fpsBtnLabel);
    auto fpsBtn = CCMenuItemSpriteExtra::create(fpsPill, this, menu_selector(ShadowRecPopup::onCycleFPS));
    fpsBtn->setPosition({ 435.f, 80.f });
    menu->addChild(fpsBtn);

    // Row 3: Quick Encoder & Quality Preset cyclers
    auto curEnc = Mod::get()->getSettingValue<std::string>("video-encoder");
    std::string shortEnc = (curEnc == "Auto (GPU)") ? "Auto GPU" :
        ((curEnc == "h264_nvenc") ? "NVENC" : ((curEnc == "hevc_nvenc") ? "NV-HEVC" :
        ((curEnc == "h264_amf") ? "AMF" : ((curEnc == "hevc_amf") ? "AMF-HEVC" :
        ((curEnc == "h264_qsv") ? "Intel QSV" : "CPU x264")))));
    auto encPill = createPill({ 102.f, 15.f }, NativeTheme::PillNeutral, 235);
    m_encLabel = CCLabelBMFont::create(std::format("Enc: {}", shortEnc).c_str(), "bigFont.fnt");
    m_encLabel->setScale(0.18f / 0.35f);
    m_encLabel->setColor(NativeTheme::TextCyan);
    m_encLabel->setPosition(encPill->getContentSize() / 2.f);
    encPill->addChild(m_encLabel);
    auto encBtn = CCMenuItemSpriteExtra::create(encPill, this, menu_selector(ShadowRecPopup::onCycleEncoder));
    encBtn->setPosition({ 304.f, 60.f });
    menu->addChild(encBtn);

    auto curQual = Mod::get()->getSettingValue<std::string>("quality-preset");
    auto qualPill = createPill({ 102.f, 15.f }, NativeTheme::PillNeutral, 235);
    m_qualLabel = CCLabelBMFont::create(std::format("Qual: {}", curQual).c_str(), "bigFont.fnt");
    m_qualLabel->setScale(0.18f / 0.35f);
    m_qualLabel->setColor(NativeTheme::TextGold);
    m_qualLabel->setPosition(qualPill->getContentSize() / 2.f);
    qualPill->addChild(m_qualLabel);
    auto qualBtn = CCMenuItemSpriteExtra::create(qualPill, this, menu_selector(ShadowRecPopup::onCycleQuality));
    qualBtn->setPosition({ 411.f, 60.f });
    menu->addChild(qualBtn);

    // ================= BOTTOM ACTION DOCK =================
    bool active = RecorderManager::get().isActive();
    auto recSpr = ButtonSprite::create(Localization::tr(active ? "stop_rec" : "start_rec").c_str(), "goldFont.fnt", active ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
    recSpr->setScale(0.58f);
    m_toggleRecBtn = CCMenuItemSpriteExtra::create(recSpr, this, menu_selector(ShadowRecPopup::onToggleManualRec));
    m_toggleRecBtn->setPosition({ 72.f, 26.f });
    menu->addChild(m_toggleRecBtn);

    auto saveSpr = ButtonSprite::create(Localization::tr("save_clip").c_str(), "goldFont.fnt", "GJ_button_01.png", 0.55f);
    saveSpr->setScale(0.58f);
    auto saveBtn = CCMenuItemSpriteExtra::create(saveSpr, this, menu_selector(ShadowRecPopup::onSaveClipNow));
    saveBtn->setPosition({ 185.f, 26.f });
    menu->addChild(saveBtn);

    auto folderSpr = ButtonSprite::create(Localization::tr("folder").c_str(), "goldFont.fnt", "GJ_button_05.png", 0.55f);
    folderSpr->setScale(0.58f);
    auto folderBtn = CCMenuItemSpriteExtra::create(folderSpr, this, menu_selector(ShadowRecPopup::onOpenFolder));
    folderBtn->setPosition({ 299.f, 26.f });
    menu->addChild(folderBtn);

    auto cfgSpr = ButtonSprite::create(Localization::tr("settings").c_str(), "goldFont.fnt", "GJ_button_02.png", 0.55f);
    cfgSpr->setScale(0.58f);
    auto cfgBtn = CCMenuItemSpriteExtra::create(cfgSpr, this, menu_selector(ShadowRecPopup::onOpenSettings));
    cfgBtn->setPosition({ 412.f, 26.f });
    menu->addChild(cfgBtn);

    updateUI(0.f);
}

void ShadowRecPopup::updateUI(float) {
    if (m_listeningHotkeySlot != 0) {
        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0) {
            m_listeningHotkeySlot = 0;
            m_heldModifierMask = 0;
            SettingsCache::get().isBindingHotkey.store(false, std::memory_order_relaxed);
            if (m_saveHkBtnLabel) {
                m_saveHkBtnLabel->setString(Mod::get()->getSettingValue<std::string>("save-hotkey-combo").c_str());
                m_saveHkBtnLabel->setColor(NativeTheme::TextGold);
            }
            if (m_recHkBtnLabel) {
                m_recHkBtnLabel->setString(Mod::get()->getSettingValue<std::string>("toggle-rec-hotkey-combo").c_str());
                m_recHkBtnLabel->setColor(NativeTheme::TextGold);
            }
            return;
        }
        std::string captured = KeybindUtils::captureCurrentCombo(m_heldModifierMask);
        if (!captured.empty()) {
            if (m_listeningHotkeySlot == 1) {
                Mod::get()->setSettingValue<std::string>("save-hotkey-combo", captured);
                if (m_saveHkBtnLabel) {
                    m_saveHkBtnLabel->setString(captured.c_str());
                    m_saveHkBtnLabel->setColor(NativeTheme::TextGold);
                }
            } else if (m_listeningHotkeySlot == 2) {
                Mod::get()->setSettingValue<std::string>("toggle-rec-hotkey-combo", captured);
                if (m_recHkBtnLabel) {
                    m_recHkBtnLabel->setString(captured.c_str());
                    m_recHkBtnLabel->setColor(NativeTheme::TextGold);
                }
            }
            m_listeningHotkeySlot = 0;
            m_heldModifierMask = 0;
            SettingsCache::get().isBindingHotkey.store(false, std::memory_order_relaxed);
            Notification::create(Localization::tr("combo_saved") + captured, NotificationIcon::Success)->show();
        }
    }

    float micPeak = AudioCapture::get().getMicPeakLevel();
    if (m_micMeterFill) {
        float clamped = std::clamp(micPeak, 0.01f, 1.0f);
        m_micMeterFill->setScaleX(clamped);
        if (clamped > 0.85f) m_micMeterFill->setColor({ 255, 75, 75 });
        else if (clamped > 0.6f) m_micMeterFill->setColor({ 255, 215, 60 });
        else m_micMeterFill->setColor({ 80, 235, 115 });
    }

    float gamePeak = AudioCapture::get().getGamePeakLevel();
    if (m_gameMeterFill) {
        float clamped = std::clamp(gamePeak, 0.01f, 1.0f);
        m_gameMeterFill->setScaleX(clamped);
    }

    refreshExtraButton();

    auto& rec = RecorderManager::get();
    m_ffmpegCheckTimer += 0.06f;
    if (m_ffmpegCheckTimer >= 1.0f) {
        m_ffmpegCheckTimer = 0.0f;
        bool ffNow = rec.isFFmpegAvailable();
        if (ffNow != m_lastFfmpegInstalled && m_ffmpegBadgePill && m_ffmpegBadgeLabel) {
            m_lastFfmpegInstalled = ffNow;
            m_ffmpegBadgePill->setColor(ffNow ? NativeTheme::PillActive : NativeTheme::PillDanger);
            m_ffmpegBadgeLabel->setString(Localization::tr(ffNow ? "ffmpeg_installed" : "ffmpeg_not_installed").c_str());
        }
    }
    bool nowActive = rec.isActive();
    bool forceStatus = false;
    if (nowActive != m_lastRecActive && m_toggleRecBtn) {
        m_lastRecActive = nowActive;
        forceStatus = true;
        auto recSpr = ButtonSprite::create(Localization::tr(nowActive ? "stop_rec" : "start_rec").c_str(), "goldFont.fnt", nowActive ? "GJ_button_06.png" : "GJ_button_01.png", 0.55f);
        recSpr->setScale(0.58f);
        m_toggleRecBtn->setNormalImage(recSpr);
    }
    // Status text only needs a few refreshes per second (it formats strings and reads replay stats under lock).
    if (!forceStatus && (++m_statusTick % 4) != 0) return;

    std::string nextStatus;
    ccColor3B nextTextColor = NativeTheme::TextWhite;
    ccColor3B nextBannerColor = NativeTheme::CardInner;

    if (rec.isDownloadingFFmpeg()) {
        nextStatus = Localization::tr("status_dl_ffmpeg");
        nextTextColor = NativeTheme::TextGold;
        nextBannerColor = { 55, 42, 12 };
    } else if (!nowActive) {
        nextStatus = Localization::tr("status_idle");
    } else if (rec.isReplayBufferMode()) {
        nextStatus = Localization::isSpanish()
            ? std::format("REPLAY ({}) - {:.0f}s EN RAM ({} MB)", rec.getActiveEncoderTag(), rec.getBufferedSeconds(), rec.getCurrentRamUsageMB())
            : std::format("REPLAY ({}) - {:.0f}s IN RAM ({} MB)", rec.getActiveEncoderTag(), rec.getBufferedSeconds(), rec.getCurrentRamUsageMB());
        nextTextColor = NativeTheme::TextCyan;
        nextBannerColor = { 15, 45, 75 };
    } else {
        uint64_t drops = rec.getDroppedOrPaddedFrames();
        uint64_t aDrops = rec.getAudioDrops();
        uint64_t vDrops = drops >= aDrops ? drops - aDrops : 0;
        nextStatus = (drops == 0)
            ? std::format("{} [{}] - 0 DROPS", Localization::tr("status_rec"), rec.getActiveEncoderTag())
            : std::format("{} [{}] - {} VIDEO / {} AUDIO DROPS", Localization::tr("status_rec"), rec.getActiveEncoderTag(), vDrops, aDrops);
        nextTextColor = (drops == 0) ? NativeTheme::TextCyan : ccColor3B{ 255, 120, 120 };
        nextBannerColor = (drops == 0) ? ccColor3B{ 15, 45, 75 } : ccColor3B{ 70, 18, 22 };
    }

    if (nextStatus != m_lastStatusText) {
        m_lastStatusText = nextStatus;
        if (m_statusLabel) {
            m_statusLabel->setString(nextStatus.c_str());
            m_statusLabel->setColor(nextTextColor);
        }
        if (m_statusBanner) m_statusBanner->setColor(nextBannerColor);
    }
}

void ShadowRecPopup::onGameVolTextChanged(std::string const& str) {
    if (m_updatingInputs) return;
    int pct = 0;
    if (!str.empty()) {
        try { pct = std::stoi(str); } catch (...) { pct = 0; }
    }
    pct = std::clamp(pct, 0, 500);
    double vol = static_cast<double>(pct) / 100.0;

    m_updatingInputs = true;
    Mod::get()->setSettingValue<double>("game-volume", vol);
    if (m_gameSlider) m_gameSlider->setValue(static_cast<float>(vol / 5.0));
    if (m_gameMuteLabel) m_gameMuteLabel->setString(Localization::tr(pct == 0 ? "mute_off" : "mute_on").c_str());
    if (m_gameMutePill) m_gameMutePill->setColor(pct == 0 ? NativeTheme::PillDanger : NativeTheme::PillActive);
    m_updatingInputs = false;
}

void ShadowRecPopup::onMicVolTextChanged(std::string const& str) {
    if (m_updatingInputs) return;
    int pct = 0;
    if (!str.empty()) {
        try { pct = std::stoi(str); } catch (...) { pct = 0; }
    }
    pct = std::clamp(pct, 0, 500);
    double vol = static_cast<double>(pct) / 100.0;

    m_updatingInputs = true;
    Mod::get()->setSettingValue<double>("mic-volume", vol);
    if (m_micSlider) m_micSlider->setValue(static_cast<float>(vol / 5.0));
    m_updatingInputs = false;
}

void ShadowRecPopup::onGameSliderChanged(CCObject* sender) {
    if (m_updatingInputs) return;
    float val = std::clamp(static_cast<SliderThumb*>(sender)->getValue() * 5.0f, 0.0f, 5.0f);
    Mod::get()->setSettingValue<double>("game-volume", static_cast<double>(val));
    int pct = static_cast<int>(std::round(val * 100.0f));
    m_updatingInputs = true;
    if (m_gameVolInput) m_gameVolInput->setString(std::to_string(pct));
    if (m_gameMuteLabel) m_gameMuteLabel->setString(Localization::tr(pct == 0 ? "mute_off" : "mute_on").c_str());
    if (m_gameMutePill) m_gameMutePill->setColor(pct == 0 ? NativeTheme::PillDanger : NativeTheme::PillActive);
    m_updatingInputs = false;
}

void ShadowRecPopup::onMicSliderChanged(CCObject* sender) {
    if (m_updatingInputs) return;
    float val = std::clamp(static_cast<SliderThumb*>(sender)->getValue() * 5.0f, 0.0f, 5.0f);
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

void ShadowRecPopup::onToggleAutoLaunchReplay(CCObject*) {
    bool cur = Mod::get()->getSettingValue<bool>("auto-replay-on-launch");
    if (cur) {
        Mod::get()->setSettingValue<bool>("auto-replay-on-launch", false);
        rebuildUI();
        return;
    }
    geode::createQuickPopup(
        Localization::tr("warn_launch_title"),
        Localization::tr("warn_launch_body"),
        Localization::tr("cancel"),
        Localization::tr("activate"),
        [this](auto, bool btn2) {
            if (btn2) {
                Mod::get()->setSettingValue<bool>("auto-replay-on-launch", true);
                Mod::get()->setSettingValue<bool>("replay-buffer-mode", true);
                rebuildUI();
            }
        }
    );
}

void ShadowRecPopup::onBindSaveHotkey(CCObject*) {
    m_listeningHotkeySlot = 1;
    SettingsCache::get().isBindingHotkey.store(true, std::memory_order_relaxed);
    m_heldModifierMask = 0;
    if (m_saveHkBtnLabel) {
        m_saveHkBtnLabel->setString(Localization::tr("press_combo").c_str());
        m_saveHkBtnLabel->setColor(NativeTheme::TextCyan);
    }
}

void ShadowRecPopup::onBindRecHotkey(CCObject*) {
    m_listeningHotkeySlot = 2;
    SettingsCache::get().isBindingHotkey.store(true, std::memory_order_relaxed);
    m_heldModifierMask = 0;
    if (m_recHkBtnLabel) {
        m_recHkBtnLabel->setString(Localization::tr("press_combo").c_str());
        m_recHkBtnLabel->setColor(NativeTheme::TextCyan);
    }
}

void ShadowRecPopup::onCycleResolution(CCObject*) {
    auto cur = Mod::get()->getSettingValue<std::string>("resolution");
    std::string next = "1920x1080";
    if (cur == "Native") next = "1920x1080";
    else if (cur == "1920x1080") next = "1280x720";
    else if (cur == "1280x720") next = "854x480";
    else next = "Native";
    Mod::get()->setSettingValue<std::string>("resolution", next);
    std::string shortRes = (next == "1920x1080") ? "1080p" : ((next == "1280x720") ? "720p" : ((next == "852x480" || next == "854x480") ? "480p" : "Native"));
    if (m_resBtnLabel) m_resBtnLabel->setString(shortRes.c_str());
    Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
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

void ShadowRecPopup::onCycleReplaySec(CCObject*) {
    int cur = static_cast<int>(Mod::get()->getSettingValue<int64_t>("replay-seconds"));
    int next = 45;
    if (cur < 30) next = 30;
    else if (cur < 45) next = 45;
    else if (cur < 60) next = 60;
    else if (cur < 90) next = 90;
    else if (cur < 120) next = 120;
    else next = 30;
    Mod::get()->setSettingValue<int64_t>("replay-seconds", next);
    int estMB = estimateReplayRamMB(next);
    if (m_repSecBtnLabel) m_repSecBtnLabel->setString(std::format("{}s ~{}M", next, estMB).c_str());
    std::string msg = Localization::isSpanish()
        ? std::format("Buffer: {}s (RAM estimada: ~{} MB)", next, estMB)
        : std::format("Buffer: {}s (Est. RAM: ~{} MB)", next, estMB);
    Notification::create(msg, NotificationIcon::Info)->show();
}

void ShadowRecPopup::onResetRecommended(CCObject*) {
    geode::createQuickPopup(
        Localization::tr("reset_title"),
        Localization::tr("reset_body"),
        Localization::tr("cancel"),
        Localization::tr("confirm"),
        [this](auto, bool btn2) {
            if (!btn2) return;
            auto m = Mod::get();
            // Restore EVERY setting to its mod.json default (language is preserved).
            std::string keepLanguage = m->getSettingValue<std::string>("language");
            m->setSettingValue<bool>("replay-attempt-only", true);
            m->setSettingValue<bool>("enabled", true);
            m->setSettingValue<bool>("replay-buffer-mode", true);
            m->setSettingValue<int64_t>("replay-seconds", 45);
            m->setSettingValue<std::string>("save-hotkey-combo", "F9");
            m->setSettingValue<std::string>("toggle-rec-hotkey-combo", "F10");
            m->setSettingValue<std::string>("record-scope", "Any Level");
            m->setSettingValue<bool>("auto-record-on-enter", true);
            m->setSettingValue<std::string>("save-mode", "100% or New Best");
            m->setSettingValue<int64_t>("min-percent-save", 20);
            m->setSettingValue<int64_t>("end-screen-seconds", 8);
            m->setSettingValue<bool>("save-on-exit", false);
            m->setSettingValue<bool>("record-practice", false);
            m->setSettingValue<bool>("auto-replay-on-launch", false);
            m->setSettingValue<std::string>("resolution", "Native");
            m->setSettingValue<int64_t>("fps", 60);
            m->setSettingValue<std::string>("video-encoder", "Auto (GPU)");
            m->setSettingValue<std::string>("quality-preset", "Speed");
            m->setSettingValue<std::string>("container-format", "mp4");
            m->setSettingValue<bool>("record-mic", true);
            m->setSettingValue<std::string>("audio-tracks", "2 Tracks (Game + Mic Separated)");
            for (int i = 1; i <= 3; ++i) {
                m->setSettingValue<bool>(std::format("extra{}-enabled", i), false);
                m->setSettingValue<std::string>(std::format("extra{}-process", i), "");
                m->setSettingValue<std::string>(std::format("extra{}-name", i), "");
                m->setSettingValue<double>(std::format("extra{}-volume", i), 1.0);
            }
            m->setSettingValue<double>("game-volume", 1.0);
            m->setSettingValue<double>("mic-volume", 1.0);
            m->setSettingValue<double>("mic-noise-gate", 0.01);
            m->setSettingValue<int64_t>("mic-sync-offset-ms", 0);
            m->setSettingValue<int64_t>("mic-device-index", -1);
            m->setSettingValue<std::string>("audio-encoder", "aac");
            m->setSettingValue<int64_t>("audio-bitrate-kbps", 192);
            m->setSettingValue<std::string>("ffmpeg-path", "ffmpeg.exe");
            m->setSettingValue<std::string>("output-dir", "");
            m->setSettingValue<int64_t>("max-clips-folder-gb", 0);
            m->setSettingValue<std::string>("rate-control", "Constant Quality (CQP/CRF)");
            m->setSettingValue<int64_t>("video-bitrate-mbps", 16);
            m->setSettingValue<bool>("pause-when-minimized", true);
            m->setSettingValue<bool>("session-report", true);
            m->setSettingValue<bool>("health-alerts", true);
            m->setSettingValue<bool>("gpu-nv12-shader", false);
            m->setSettingValue<bool>("fast-color-path", false);
            m->setSettingValue<bool>("gpu-downscale", false);
            m->setSettingValue<std::string>("ffmpeg-priority", "Below Normal");
            m->setSettingValue<std::string>("language", keepLanguage);
            SettingsCache::get().refreshAll();
            if (AudioCapture::get().isMicDeviceRunning()) AudioCapture::get().restartMicrophone();
            rebuildUI();
            Notification::create(Localization::tr("reset_done"), NotificationIcon::Success)->show();
        }
    );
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
    recSpr->setScale(0.58f);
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
        rec.addChapterMarker("Manual Highlight");
        Notification::create(
            Localization::isSpanish()
                ? "Marcador guardado (usa Detener / F10 para cerrar el video)"
                : "Chapter marker saved (use Stop / F10 to finish the video)",
            NotificationIcon::Info
        )->show();
    }
}

void ShadowRecPopup::onOpenFolder(CCObject*) {
    auto outPath = Mod::get()->getSettingValue<asp::fs::Path>("output-dir");
    if (outPath.empty()) {
        outPath = Mod::get()->getSaveDir() / "clips";
    }
    std::error_code ec;
    std::filesystem::create_directories(srFsPathFromUtf8(outPath.string()), ec);
    file::openFolder(outPath);
}

void ShadowRecPopup::onOpenSettings(CCObject*) {
    geode::openSettingsPopup(Mod::get());
}

void ShadowRecPopup::refreshExtraButton() {
    if (!m_extraBtn || !m_extraLbl) return;
    int n = mixerTrackCount();
    if (n == m_lastExtraCount) return;
    m_lastExtraCount = n;
    bool es = Localization::isSpanish();
    char const* word = n == 1 ? (es ? "PISTA" : "TRACK") : (es ? "PISTAS" : "TRACKS");
    m_extraLbl->setString(std::format("{} {}", n, word).c_str());
    m_extraLbl->limitLabelWidth(48.f, 0.5f, 0.1f);
}

void ShadowRecPopup::onOpenExtraMixer(CCObject*) {
    if (auto popup = ExtraMixerPopup::create()) popup->show();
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

void ShadowRecPopup::onOpenGuide(CCObject*) {
    HelpInfoPopup::create(Localization::tr("guide_title"), Localization::tr("guide_body"))->show();
}

void ShadowRecPopup::onToggleGameMute(CCObject*) {
    float cur = static_cast<float>(Mod::get()->getSettingValue<double>("game-volume"));
    float next = 0.0f;
    if (cur > 0.001f) {
        m_savedGameVolBeforeMute = cur;
        next = 0.0f;
    } else {
        next = (m_savedGameVolBeforeMute > 0.05f) ? m_savedGameVolBeforeMute : 1.0f;
    }
    Mod::get()->setSettingValue<double>("game-volume", next);
    SettingsCache::get().gameVolume.store(next, std::memory_order_relaxed);
    rebuildUI();
}

void ShadowRecPopup::onToggleAudioTracks(CCObject*) {
    auto cur = Mod::get()->getSettingValue<std::string>("audio-tracks");
    std::string next = (cur == "1 Track (Mixed)") ? "2 Tracks (Game + Mic Separated)" : "1 Track (Mixed)";
    Mod::get()->setSettingValue<std::string>("audio-tracks", next);
    rebuildUI();
    Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
}

void ShadowRecPopup::onTogglePracticeRec(CCObject*) {
    bool next = !Mod::get()->getSettingValue<bool>("record-practice");
    Mod::get()->setSettingValue<bool>("record-practice", next);
    rebuildUI();
}

void ShadowRecPopup::onCycleEncoder(CCObject*) {
    auto cur = Mod::get()->getSettingValue<std::string>("video-encoder");
    std::string next = "Auto (GPU)";
    if (cur == "Auto (GPU)") next = "h264_nvenc";
    else if (cur == "h264_nvenc") next = "hevc_nvenc";
    else if (cur == "hevc_nvenc") next = "h264_amf";
    else if (cur == "h264_amf") next = "hevc_amf";
    else if (cur == "hevc_amf") next = "h264_qsv";
    else if (cur == "h264_qsv") next = "libx264";
    else next = "Auto (GPU)";
    Mod::get()->setSettingValue<std::string>("video-encoder", next);
    rebuildUI();
    Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
}

void ShadowRecPopup::onCycleQuality(CCObject*) {
    auto cur = Mod::get()->getSettingValue<std::string>("quality-preset");
    std::string next = "Speed";
    if (cur == "Speed") next = "Balanced";
    else if (cur == "Balanced") next = "Quality";
    else next = "Speed";
    Mod::get()->setSettingValue<std::string>("quality-preset", next);
    rebuildUI();
    Notification::create(Localization::tr("mode_next_session"), NotificationIcon::Info)->show();
}

void ShadowRecPopup::onApplyListMode(CCObject*) {
    std::string title = Localization::isSpanish() ? "Modo Raw / Demonlist" : "Raw / Demonlist Mode";
    std::string body = Localization::isSpanish()
        ? "Configura el mod para records oficiales:\n- Grabacion Directa (no corta intentos)\n- Formato MKV (a prueba de crasheos)\n- 1 Pista Mezclada (clicks audibles en YouTube)\n- Guardar al salir ON + Microfono ON\n\nActivar ahora?"
        : "Configures the mod for official records:\n- Direct Recording (never cuts attempts)\n- MKV Format (crash-safe container)\n- 1 Mixed Track (clicks audible on YouTube)\n- Save on Exit ON + Mic ON\n\nApply now?";
    geode::createQuickPopup(
        title,
        body,
        Localization::tr("cancel"),
        Localization::tr("confirm"),
        [this](auto, bool btn2) {
            if (!btn2) return;
            auto m = Mod::get();
            m->setSettingValue<bool>("enabled", true);
            m->setSettingValue<bool>("replay-buffer-mode", false);
            m->setSettingValue<std::string>("container-format", "mkv");
            m->setSettingValue<std::string>("audio-tracks", "1 Track (Mixed)");
            m->setSettingValue<bool>("record-mic", true);
            m->setSettingValue<std::string>("record-scope", "Any Level");
            m->setSettingValue<bool>("auto-record-on-enter", true);
            m->setSettingValue<bool>("save-on-exit", true);
            m->setSettingValue<bool>("auto-replay-on-launch", false);
            m->setSettingValue<bool>("pause-when-minimized", false);
            m->setSettingValue<std::string>("ffmpeg-priority", "Normal");
            m->setSettingValue<std::string>("quality-preset", "Quality");
            m->setSettingValue<std::string>("rate-control", "Constant Quality (CQP/CRF)");
            if (m->getSettingValue<int64_t>("video-bitrate-mbps") < 35) {
                m->setSettingValue<int64_t>("video-bitrate-mbps", 35);
            }
            SettingsCache::get().refreshAll();
            rebuildUI();
            bool isCpu = (m->getSettingValue<std::string>("video-encoder") == "libx264")
                || (RecorderManager::get().getActiveEncoderTag().find("CPU") != std::string::npos);
            if (isCpu) {
                std::string warn = Localization::isSpanish()
                    ? "Modo RAW activado (aviso: usando CPU libx264, revisa FPS en 1080p60)"
                    : "RAW Mode enabled (warning: CPU libx264 active, check 1080p60 FPS)";
                Notification::create(warn, NotificationIcon::Warning)->show();
            } else {
                std::string done = Localization::isSpanish()
                    ? "Modo Raw/Demonlist activado (MKV + 1 Pista + Directo + Quality)"
                    : "Raw/Demonlist Mode enabled (MKV + 1 Track + Direct + Quality)";
                Notification::create(done, NotificationIcon::Success)->show();
            }
        }
    );
}
