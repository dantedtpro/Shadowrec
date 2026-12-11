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
    if (!Popup::init(404.f, 264.f, "GJ_square02.png")) return false;
    this->setTitle(m_titleText);

    auto winSize = m_mainLayer->getContentSize();

    auto mdArea = MDTextArea::create(m_bodyText, { winSize.width - 34.f, winSize.height - 60.f });
    mdArea->setPosition({ winSize.width / 2.f, (winSize.height - 26.f) / 2.f });
    m_mainLayer->addChild(mdArea, 5);

    return true;
}
