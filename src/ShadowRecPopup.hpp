#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include "AudioCapture.hpp"

class ShadowRecPopup : public geode::Popup {
protected:
    bool init() override;
    void updateUI(float dt);

    void onPrevMic(cocos2d::CCObject*);
    void onNextMic(cocos2d::CCObject*);
    void onGameSliderChanged(cocos2d::CCObject*);
    void onMicSliderChanged(cocos2d::CCObject*);
    void onCycleScope(cocos2d::CCObject*);
    void onToggleReplayMode(cocos2d::CCObject*);
    void onToggleManualRec(cocos2d::CCObject*);
    void onSaveClipNow(cocos2d::CCObject*);
    void onClearWhitelist(cocos2d::CCObject*);
    void onOpenFolder(cocos2d::CCObject*);
    void onOpenSettings(cocos2d::CCObject*);

    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    cocos2d::CCLabelBMFont* m_micLabel = nullptr;
    cocos2d::CCLabelBMFont* m_gameVolLabel = nullptr;
    cocos2d::CCLabelBMFont* m_micVolLabel = nullptr;
    cocos2d::CCLabelBMFont* m_scopeLabel = nullptr;
    cocos2d::CCLabelBMFont* m_replayLabel = nullptr;
    cocos2d::CCLabelBMFont* m_wlCountLabel = nullptr;
    cocos2d::CCLayerColor* m_micMeterFill = nullptr;
    CCMenuItemSpriteExtra* m_toggleRecBtn = nullptr;

    std::vector<AudioDeviceInfo> m_mics;
    int m_micListPos = 0;

public:
    static ShadowRecPopup* create();
};
