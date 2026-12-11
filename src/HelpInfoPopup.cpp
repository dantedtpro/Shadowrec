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
    if (!Popup::init(350.f, 230.f, "GJ_square02.png")) return false;
    this->setTitle(m_titleText);

    auto winSize = m_mainLayer->getContentSize();

    // Inset dark glass card (0.5f scale so 80x80 9-slice renders cleanly)
    auto cardBg = CCScale9Sprite::create("square02b_001.png");
    cardBg->setColor({ 12, 16, 26 });
    cardBg->setOpacity(205);
    cardBg->setContentSize({ (winSize.width - 28.f) * 2.f, (winSize.height - 54.f) * 2.f });
    cardBg->setScale(0.5f);
    cardBg->setPosition({ winSize.width / 2.f, (winSize.height - 24.f) / 2.f });
    m_mainLayer->addChild(cardBg, 1);

    auto textArea = SimpleTextArea::create(m_bodyText, "chatFont.fnt", 0.72f, winSize.width - 46.f);
    textArea->setColor({ 238, 243, 250, 255 });
    textArea->setAnchorPoint({ 0.5f, 1.f });
    textArea->setPosition({ winSize.width / 2.f, winSize.height - 46.f });
    m_mainLayer->addChild(textArea, 5);

    return true;
}
