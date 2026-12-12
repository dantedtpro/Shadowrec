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
            case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return "Ctrl";
            case VK_SHIFT:   case VK_LSHIFT:   case VK_RSHIFT:   return "Shift";
            case VK_MENU:    case VK_LMENU:    case VK_RMENU:    return "Alt";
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
        if (up == "CTRL" || up == "CONTROL") return VK_CONTROL;
        if (up == "SHIFT") return VK_SHIFT;
        if (up == "ALT") return VK_MENU;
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
        std::vector<std::string> tokens;
        std::stringstream ss(comboStr);
        std::string token;
        while (std::getline(ss, token, '+')) {
            if (!token.empty()) tokens.push_back(token);
        }
        if (tokens.empty()) return res;

        // If it's a single token (e.g. "Ctrl", "Shift", "Alt", "F9"), treat it directly as mainVk
        if (tokens.size() == 1) {
            res.mainVk = nameToVk(tokens[0]);
            return res;
        }

        // Otherwise, earlier tokens are modifiers and the last token is mainVk
        for (size_t i = 0; i < tokens.size(); ++i) {
            std::string up = tokens[i];
            std::transform(up.begin(), up.end(), up.begin(), ::toupper);
            bool isLast = (i + 1 == tokens.size());
            if (!isLast && (up == "CTRL" || up == "CONTROL")) res.ctrl = true;
            else if (!isLast && up == "SHIFT") res.shift = true;
            else if (!isLast && up == "ALT") res.alt = true;
            else {
                int vk = nameToVk(tokens[i]);
                if (vk != 0) res.mainVk = vk;
            }
        }
        return res;
    }

    static bool isComboPressed(ParsedKeybind const& kb) {
        if (kb.mainVk == 0) return false;
        if ((GetAsyncKeyState(kb.mainVk) & 0x8000) == 0) return false; // fast path: key not down
        // Only trigger hotkeys when Geometry Dash is the active foreground window
        HWND fgWin = GetForegroundWindow();
        if (!fgWin) return false;
        DWORD fgPid = 0;
        GetWindowThreadProcessId(fgWin, &fgPid);
        if (fgPid != GetCurrentProcessId()) return false;

        bool ctrlDown = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        bool altDown = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        bool mainDown = (GetAsyncKeyState(kb.mainVk) & 0x8000) != 0;

        if (!mainDown) return false;
        // If mainVk itself is a modifier, don't require it to be false
        bool ctrlOk  = (kb.mainVk == VK_CONTROL) ? true : (ctrlDown == kb.ctrl);
        bool shiftOk = (kb.mainVk == VK_SHIFT)   ? true : (shiftDown == kb.shift);
        bool altOk   = (kb.mainVk == VK_MENU)    ? true : (altDown == kb.alt);
        return ctrlOk && shiftOk && altOk;
    }

    // Captures either a combo (Ctrl+Shift+S) immediately, OR a standalone modifier (Ctrl / Shift / Alt) on release
    static std::string captureCurrentCombo(int& heldModifierMask) {
        bool ctrlDown  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shiftDown = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        bool altDown   = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;

        // First check if any non-modifier key is pressed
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
                    heldModifierMask = 0;
                    std::string out;
                    if (ctrlDown) out += "Ctrl+";
                    if (shiftDown) out += "Shift+";
                    if (altDown) out += "Alt+";
                    out += keyName;
                    return out;
                }
            }
        }

        // Track modifiers being held
        int currentMask = (ctrlDown ? 1 : 0) | (shiftDown ? 2 : 0) | (altDown ? 4 : 0);
        if (currentMask != 0) {
            heldModifierMask |= currentMask;
            return "";
        }

        // All modifiers released! If user pressed & released modifier(s) without another key, bind that!
        if (heldModifierMask != 0) {
            int mask = heldModifierMask;
            heldModifierMask = 0;
            std::string out;
            if (mask & 1) out += (out.empty() ? "" : "+") + std::string("Ctrl");
            if (mask & 2) out += (out.empty() ? "" : "+") + std::string("Shift");
            if (mask & 4) out += (out.empty() ? "" : "+") + std::string("Alt");
            return out;
        }
        return "";
    }
};
