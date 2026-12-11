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
    if (!Popup::init(356.f, 234.f, "GJ_square02.png")) return false;
    this->setTitle(m_titleText);

    auto winSize = m_mainLayer->getContentSize();

    auto outerBg = CCScale9Sprite::create("square02b_001.png");
    outerBg->setColor({ 15, 19, 29 });
    outerBg->setOpacity(235);
    outerBg->setContentSize({ (winSize.width - 18.f) * 2.f, (winSize.height - 34.f) * 2.f });
    outerBg->setScale(0.5f);
    outerBg->setPosition({ winSize.width / 2.f, winSize.height / 2.f - 10.f });
    m_mainLayer->addChild(outerBg, 1);

    auto cardBg = CCScale9Sprite::create("square02b_001.png");
    cardBg->setColor({ 22, 27, 40 });
    cardBg->setOpacity(245);
    cardBg->setContentSize({ (winSize.width - 30.f) * 2.f, (winSize.height - 56.f) * 2.f });
    cardBg->setScale(0.5f);
    cardBg->setPosition({ winSize.width / 2.f, (winSize.height - 24.f) / 2.f });
    m_mainLayer->addChild(cardBg, 2);

    auto textArea = SimpleTextArea::create(m_bodyText, "chatFont.fnt", 0.72f, winSize.width - 48.f);
    textArea->setColor({ 241, 245, 249, 255 });
    textArea->setAnchorPoint({ 0.5f, 1.f });
    textArea->setPosition({ winSize.width / 2.f, winSize.height - 46.f });
    m_mainLayer->addChild(textArea, 5);

    return true;
}
