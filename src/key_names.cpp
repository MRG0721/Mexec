// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2019 M.R.G.

#include "key_names.h"

#include <windows.h>

#include <string>

// CS:GO uses Source engine key names, which differ from Windows VK names.
std::string KeyNameFromVirtualKey(unsigned int virtualKey)
{
    if (virtualKey >= 'A' && virtualKey <= 'Z')
    {
        return std::string(1, static_cast<char>(virtualKey));
    }
    if (virtualKey >= '0' && virtualKey <= '9')
    {
        return std::string(1, static_cast<char>(virtualKey));
    }
    if (virtualKey >= VK_F1 && virtualKey <= VK_F12)
    {
        return "F" + std::to_string(virtualKey - VK_F1 + 1);
    }

    switch (virtualKey)
    {
    case VK_BACK: return "BACKSPACE";
    case VK_TAB: return "TAB";
    case VK_CLEAR: return "CLEAR";
    case VK_RETURN: return "ENTER";
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT: return "SHIFT";
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL: return "CTRL";
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU: return "ALT";
    case VK_PAUSE: return "PAUSE";
    case VK_CAPITAL: return "CAPSLOCK";
    case VK_SPACE: return "SPACE";
    case VK_PRIOR: return "PGUP";
    case VK_NEXT: return "PGDN";
    case VK_END: return "END";
    case VK_HOME: return "HOME";
    case VK_LEFT: return "LEFTARROW";
    case VK_UP: return "UPARROW";
    case VK_RIGHT: return "RIGHTARROW";
    case VK_DOWN: return "DOWNARROW";
    case VK_SNAPSHOT: return "PRINTSCREEN";
    case VK_INSERT: return "INS";
    case VK_DELETE: return "DEL";
    case VK_NUMPAD0: return "KP_INS";
    case VK_NUMPAD1: return "KP_END";
    case VK_NUMPAD2: return "KP_DOWNARROW";
    case VK_NUMPAD3: return "KP_PGDN";
    case VK_NUMPAD4: return "KP_LEFTARROW";
    case VK_NUMPAD5: return "KP_5";
    case VK_NUMPAD6: return "KP_RIGHTARROW";
    case VK_NUMPAD7: return "KP_HOME";
    case VK_NUMPAD8: return "KP_UPARROW";
    case VK_NUMPAD9: return "KP_PGUP";
    case VK_MULTIPLY: return "KP_MULTIPLY";
    case VK_ADD: return "KP_PLUS";
    case VK_SEPARATOR: return "KP_COMMA";
    case VK_SUBTRACT: return "KP_MINUS";
    case VK_DECIMAL: return "KP_DEL";
    case VK_DIVIDE: return "KP_SLASH";
    case VK_NUMLOCK: return "NUMLOCK";
    case VK_SCROLL: return "SCROLLLOCK";
    case VK_OEM_1: return "SEMICOLON";
    case VK_OEM_PLUS: return "PLUS";
    case VK_OEM_COMMA: return "COMMA";
    case VK_OEM_MINUS: return "MINUS";
    case VK_OEM_PERIOD: return "PERIOD";
    case VK_OEM_2: return "SLASH";
    case VK_OEM_3: return "TILDE";
    case VK_OEM_4: return "LBRACKET";
    case VK_OEM_5: return "BACKSLASH";
    case VK_OEM_6: return "RBRACKET";
    case VK_OEM_7: return "APOSTROPHE";
    default: return std::string();
    }
}

std::string MouseNameFromMessage(
    unsigned int mouseMessage,
    unsigned int mouseData)
{
    switch (mouseMessage)
    {
    case WM_LBUTTONDOWN:
        return "mouse1";
    case WM_RBUTTONDOWN:
        return "mouse2";
    case WM_MBUTTONDOWN:
        return "mouse3";
    case WM_XBUTTONDOWN:
        switch (HIWORD(mouseData))
        {
        case XBUTTON1:
            return "mouse4";
        case XBUTTON2:
            return "mouse5";
        default:
            return std::string();
        }
    case WM_MOUSEWHEEL:
    {
        const int delta = static_cast<short>(HIWORD(mouseData));
        if (delta > 0)
        {
            return "mwheelup";
        }
        if (delta < 0)
        {
            return "mwheeldown";
        }
        return std::string();
    }
    default:
        return std::string();
    }
}
