#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include "AudioCapture.hpp"

class ShadowRecPopup : public geode::Popup {
protected:
    bool init() override;
    void onClose(cocos2d::CCObject* sender) override;
    void updateUI(float dt);
    void rebuildUI();

    void onGameVolTextChanged(std::string const& str);
    void onMicVolTextChanged(std::string const& str);

    void onToggleLanguage(cocos2d::CCObject*);
    void onPrevMic(cocos2d::CCObject*);
    void onNextMic(cocos2d::CCObject*);
    void onToggleMicMute(cocos2d::CCObject*);
    void onToggleGameMute(cocos2d::CCObject*);
    void onToggleAudioTracks(cocos2d::CCObject*);
    void onTogglePracticeRec(cocos2d::CCObject*);
    void onCycleEncoder(cocos2d::CCObject*);
    void onCycleQuality(cocos2d::CCObject*);
    void onGameSliderChanged(cocos2d::CCObject*);
    void onMicSliderChanged(cocos2d::CCObject*);
    void onCycleNoiseGate(cocos2d::CCObject*);

    void onCycleScope(cocos2d::CCObject*);
    void onToggleReplayMode(cocos2d::CCObject*);
    void onToggleAutoEnter(cocos2d::CCObject*);
    void onToggleSaveExit(cocos2d::CCObject*);
    void onToggleAutoLaunchReplay(cocos2d::CCObject*);
    void onClearWhitelist(cocos2d::CCObject*);

    void onBindSaveHotkey(cocos2d::CCObject*);
    void onBindRecHotkey(cocos2d::CCObject*);
    void onCycleFPS(cocos2d::CCObject*);
    void onCycleResolution(cocos2d::CCObject*);
    void onCycleReplaySec(cocos2d::CCObject*);
    void onResetRecommended(cocos2d::CCObject*);
    void onApplyListMode(cocos2d::CCObject*);

    void onToggleManualRec(cocos2d::CCObject*);
    void onSaveClipNow(cocos2d::CCObject*);
    void onOpenFolder(cocos2d::CCObject*);
    void onOpenSettings(cocos2d::CCObject*);

    void onOpenExtraMixer(cocos2d::CCObject*);
    void onHelpMixer(cocos2d::CCObject*);
    void onHelpScope(cocos2d::CCObject*);
    void onHelpMode(cocos2d::CCObject*);
    void onHelpLifecycle(cocos2d::CCObject*);
    void onHelpHotkeys(cocos2d::CCObject*);
    void onOpenGuide(cocos2d::CCObject*);

    CCMenuItemSpriteExtra* createHelpButton(cocos2d::CCPoint pos, cocos2d::SEL_MenuHandler selector, cocos2d::CCMenu* menu);
    cocos2d::extension::CCScale9Sprite* createCard(cocos2d::CCPoint center, cocos2d::CCSize size, cocos2d::ccColor3B color = { 14, 19, 30 }, GLubyte opacity = 190);
    cocos2d::extension::CCScale9Sprite* createPill(cocos2d::CCSize size, cocos2d::ccColor3B color, GLubyte opacity = 235);

    cocos2d::CCNode* m_contentContainer = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    cocos2d::extension::CCScale9Sprite* m_statusBanner = nullptr;
    cocos2d::extension::CCScale9Sprite* m_ffmpegBadgePill = nullptr;
    cocos2d::CCLabelBMFont* m_ffmpegBadgeLabel = nullptr;
    bool m_lastFfmpegInstalled = false;
    float m_ffmpegCheckTimer = 0.0f;

    cocos2d::CCLabelBMFont* m_micLabel = nullptr;
    cocos2d::CCLabelBMFont* m_micMuteLabel = nullptr;
    cocos2d::CCLabelBMFont* m_gateLabel = nullptr;
    cocos2d::CCLabelBMFont* m_scopeLabel = nullptr;
    cocos2d::CCLabelBMFont* m_replayLabel = nullptr;
    cocos2d::CCLabelBMFont* m_autoEnterLabel = nullptr;
    cocos2d::CCLabelBMFont* m_saveExitLabel = nullptr;
    cocos2d::CCLabelBMFont* m_autoLaunchLabel = nullptr;
    cocos2d::CCLabelBMFont* m_wlCountLabel = nullptr;
    cocos2d::CCLabelBMFont* m_saveHkBtnLabel = nullptr;
    cocos2d::CCLabelBMFont* m_recHkBtnLabel = nullptr;
    cocos2d::CCLabelBMFont* m_fpsBtnLabel = nullptr;
    cocos2d::CCLabelBMFont* m_resBtnLabel = nullptr;
    cocos2d::CCLabelBMFont* m_gameMuteLabel = nullptr;
    cocos2d::CCLabelBMFont* m_tracksLabel = nullptr;
    cocos2d::CCLabelBMFont* m_pracLabel = nullptr;
    cocos2d::CCLabelBMFont* m_encLabel = nullptr;
    cocos2d::CCLabelBMFont* m_qualLabel = nullptr;
    float m_savedGameVolBeforeMute = 1.0f;
    std::string m_lastStatusText;
    bool m_lastRecActive = false;
    cocos2d::extension::CCScale9Sprite* m_gameMutePill = nullptr;
    cocos2d::CCLabelBMFont* m_repSecBtnLabel = nullptr;

    cocos2d::CCLayerColor* m_micMeterFill = nullptr;
    cocos2d::CCLayerColor* m_gameMeterFill = nullptr;
    CCMenuItemSpriteExtra* m_toggleRecBtn = nullptr;
    int m_lastExtraCount = 0;
    CCMenuItemSpriteExtra* m_extraBtn = nullptr;
    cocos2d::CCLabelBMFont* m_extraLbl = nullptr;
    void refreshExtraButton();

    Slider* m_gameSlider = nullptr;
    Slider* m_micSlider = nullptr;
    geode::TextInput* m_gameVolInput = nullptr;
    geode::TextInput* m_micVolInput = nullptr;
    bool m_updatingInputs = false;

    int m_listeningHotkeySlot = 0; // 0 = none, 1 = save-hotkey-combo, 2 = toggle-rec-hotkey-combo
    int m_heldModifierMask = 0;
    std::vector<AudioDeviceInfo> m_mics;
    int m_micListPos = 0;

public:
    static ShadowRecPopup* create();
};
