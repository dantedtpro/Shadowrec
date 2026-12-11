#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#include <cctype>

struct ParsedKeybind {
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    int mainVk = 0;
};

class KeybindUtils {
public:
    static std::string vkToName(int vk) {
        if (vk >= VK_F1 && vk <= VK_F24) {
            return "F" + std::to_string(vk - VK_F1 + 1);
        }
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
            return std::string(1, static_cast<char>(vk));
        }
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
            return "Num" + std::to_string(vk - VK_NUMPAD0);
        }
        switch (vk) {
            case VK_SPACE: return "Space";
            case VK_RETURN: return "Enter";
            case VK_TAB: return "Tab";
            case VK_BACK: return "Backspace";
            case VK_INSERT: return "Insert";
            case VK_DELETE: return "Delete";
            case VK_HOME: return "Home";
            case VK_END: return "End";
            case VK_PRIOR: return "PageUp";
            case VK_NEXT: return "PageDown";
            case VK_UP: return "Up";
            case VK_DOWN: return "Down";
            case VK_LEFT: return "Left";
            case VK_RIGHT: return "Right";
            case VK_OEM_PLUS: return "Plus";
            case VK_OEM_MINUS: return "Minus";
            case VK_OEM_COMMA: return "Comma";
            case VK_OEM_PERIOD: return "Period";
            case VK_OEM_3: return "Tilde";
            case VK_MULTIPLY: return "Num*";
            case VK_ADD: return "Num+";
            case VK_SUBTRACT: return "Num-";
            case VK_DIVIDE: return "Num/";
            default: return "";
        }
    }

    static int nameToVk(std::string name) {
        std::string up = name;
        std::transform(up.begin(), up.end(), up.begin(), ::toupper);
        if (up.size() == 1) {
            char c = up[0];
            if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')) return static_cast<int>(c);
        }
        if (up.size() >= 2 && up[0] == 'F') {
            try {
                int fNum = std::stoi(up.substr(1));
                if (fNum >= 1 && fNum <= 24) return VK_F1 + (fNum - 1);
            } catch (...) {}
        }
        if (up.rfind("NUM", 0) == 0 && up.size() == 4 && std::isdigit(up[3])) {
            return VK_NUMPAD0 + (up[3] - '0');
        }
        if (up == "SPACE") return VK_SPACE;
        if (up == "ENTER") return VK_RETURN;
        if (up == "TAB") return VK_TAB;
        if (up == "BACKSPACE") return VK_BACK;
        if (up == "INSERT") return VK_INSERT;
        if (up == "DELETE") return VK_DELETE;
        if (up == "HOME") return VK_HOME;
        if (up == "END") return VK_END;
        if (up == "PAGEUP") return VK_PRIOR;
        if (up == "PAGEDOWN") return VK_NEXT;
        if (up == "UP") return VK_UP;
        if (up == "DOWN") return VK_DOWN;
        if (up == "LEFT") return VK_LEFT;
        if (up == "RIGHT") return VK_RIGHT;
        if (up == "PLUS") return VK_OEM_PLUS;
        if (up == "MINUS") return VK_OEM_MINUS;
        if (up == "COMMA") return VK_OEM_COMMA;
        if (up == "PERIOD") return VK_OEM_PERIOD;
        if (up == "TILDE") return VK_OEM_3;
        if (up == "NUM*") return VK_MULTIPLY;
        if (up == "NUM+") return VK_ADD;
        if (up == "NUM-") return VK_SUBTRACT;
        if (up == "NUM/") return VK_DIVIDE;
        return 0;
    }

    static ParsedKeybind parseCombo(std::string const& comboStr) {
        ParsedKeybind res;
        std::stringstream ss(comboStr);
        std::string token;
        while (std::getline(ss, token, '+')) {
            std::string up = token;
            std::transform(up.begin(), up.end(), up.begin(), ::toupper);
            if (up == "CTRL" || up == "CONTROL") res.ctrl = true;
            else if (up == "SHIFT") res.shift = true;
            else if (up == "ALT") res.alt = true;
            else {
                int vk = nameToVk(token);
                if (vk != 0) res.mainVk = vk;
            }
        }
        return res;
    }

    static bool isComboPressed(ParsedKeybind const& kb) {
        if (kb.mainVk == 0) return false;
        bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        bool mainDown = (GetAsyncKeyState(kb.mainVk) & 0x8000) != 0;

        return mainDown && (ctrlDown == kb.ctrl) && (shiftDown == kb.shift) && (altDown == kb.alt);
    }

    static std::string captureCurrentCombo() {
        bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;

        for (int vk = 8; vk <= 254; ++vk) {
            if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
                vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
                vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
                vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                vk == VK_ESCAPE) {
                continue;
            }
            if ((GetAsyncKeyState(vk) & 0x8000) != 0) {
                std::string keyName = vkToName(vk);
                if (!keyName.empty()) {
                    std::string out;
                    if (ctrlDown) out += "Ctrl+";
                    if (shiftDown) out += "Shift+";
                    if (altDown) out += "Alt+";
                    out += keyName;
                    return out;
                }
            }
        }
        return "";
    }
};
