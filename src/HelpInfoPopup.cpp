#include "HelpInfoPopup.hpp"

using namespace geode::prelude;

HelpInfoPopup* HelpInfoPopup::create(std::string const& title, std::string const& body) {
    auto ret = new HelpInfoPopup();
    ret->m_titleText = title;
    ret->m_bodyText = body;
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool HelpInfoPopup::init() {
    if (!Popup::init(345.f, 225.f, "GJ_square02.png")) return false;
    this->setTitle(m_titleText);

    auto winSize = m_mainLayer->getContentSize();

    if (m_closeBtn) {
        m_closeBtn->setVisible(false);
    }

    auto menu = CCMenu::create();
    menu->setPosition({ 0.f, 0.f });
    m_mainLayer->addChild(menu, 25);

    // Polished rounded-style X close button
    auto xPanel = CCScale9Sprite::create("GJ_button_06.png");
    xPanel->setContentSize({ 26.f, 26.f });
    auto xLabel = CCLabelBMFont::create("X", "bigFont.fnt");
    xLabel->setScale(0.52f);
    xLabel->setPosition({ 13.f, 14.f });
    xPanel->addChild(xLabel);

    auto closeXBtn = CCMenuItemSpriteExtra::create(xPanel, this, menu_selector(Popup::onClose));
    closeXBtn->setPosition({ winSize.width - 18.f, winSize.height - 18.f });
    menu->addChild(closeXBtn);

    // Inset dark glass card
    auto cardBg = CCScale9Sprite::create("square02b_001.png");
    cardBg->setColor({ 12, 16, 26 });
    cardBg->setOpacity(195);
    cardBg->setContentSize({ winSize.width - 28.f, winSize.height - 54.f });
    cardBg->setPosition({ winSize.width / 2.f, (winSize.height - 26.f) / 2.f });
    m_mainLayer->addChild(cardBg, 1);

    auto textArea = SimpleTextArea::create(m_bodyText, "chatFont.fnt", 0.74f, winSize.width - 46.f);
    textArea->setColor({ 238, 243, 250, 255 });
    textArea->setAnchorPoint({ 0.5f, 1.f });
    textArea->setPosition({ winSize.width / 2.f, winSize.height - 46.f });
    m_mainLayer->addChild(textArea, 5);

    return true;
}
