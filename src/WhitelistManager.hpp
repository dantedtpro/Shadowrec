#pragma once
#include <Geode/Geode.hpp>
#include <string>
#include <vector>
#include <algorithm>

class WhitelistManager {
public:
    static std::string makeKey(GJGameLevel* level) {
        if (!level) return "";
        if (level->m_levelID.value() > 0) {
            return "id:" + std::to_string(level->m_levelID.value());
        }
        return "local:" + std::string(level->m_levelName);
    }

    static std::vector<std::string> getList() {
        return geode::Mod::get()->getSavedValue<std::vector<std::string>>("whitelist-levels");
    }

    static bool isWhitelisted(GJGameLevel* level) {
        auto key = makeKey(level);
        if (key.empty()) return false;
        auto list = getList();
        return std::find(list.begin(), list.end(), key) != list.end();
    }

    static bool toggleLevel(GJGameLevel* level) {
        auto key = makeKey(level);
        if (key.empty()) return false;
        auto list = getList();
        auto it = std::find(list.begin(), list.end(), key);
        bool added = false;
        if (it != list.end()) {
            list.erase(it);
            added = false;
        } else {
            list.push_back(key);
            added = true;
        }
        geode::Mod::get()->setSavedValue("whitelist-levels", list);
        (void)geode::Mod::get()->saveData();
        return added;
    }

    static void clearAll() {
        geode::Mod::get()->setSavedValue("whitelist-levels", std::vector<std::string>{});
        (void)geode::Mod::get()->saveData();
    }
};
