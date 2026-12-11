#pragma once
#include <Geode/Geode.hpp>
#include <string>

class HelpInfoPopup : public geode::Popup {
protected:
    std::string m_titleText;
    std::string m_bodyText;
    bool init() override;

public:
    static HelpInfoPopup* create(std::string const& title, std::string const& body);
};
