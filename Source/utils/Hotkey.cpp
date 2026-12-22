// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 2 of the License, or
// (at your option) any later version.
//
// trgkASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with trgkASIO.  If not, see <http://www.gnu.org/licenses/>.
//

#include "Hotkey.h"

#include <cwctype>
#include <cstdio>
#include <vector>

namespace {
    struct ModifierName {
        UINT modifier;
        const wchar_t *name;
    };

    // In display order.
    const ModifierName modifierNames[] = {
            {MOD_CONTROL, L"Ctrl"},
            {MOD_ALT,     L"Alt"},
            {MOD_SHIFT,   L"Shift"},
            {MOD_WIN,     L"Win"},
    };

    std::wstring toLower(std::wstring s) {
        for (auto &c: s) c = (wchar_t) std::towlower(c);
        return s;
    }

    std::wstring keyName(UINT vk) {
        if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
            return std::wstring(1, (wchar_t) vk);
        }
        if (vk >= VK_F1 && vk <= VK_F24) {
            return L"F" + std::to_wstring(vk - VK_F1 + 1);
        }
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
            return L"Num" + std::to_wstring(vk - VK_NUMPAD0);
        }
        wchar_t buf[8];
        swprintf(buf, 8, L"0x%02X", vk);
        return buf;
    }

    std::optional<UINT> parseKeyName(const std::wstring &name) {
        auto lower = toLower(name);
        if (lower.size() == 1) {
            auto c = (wchar_t) std::towupper(lower[0]);
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
            return std::nullopt;
        }
        try {
            if (lower.rfind(L"num", 0) == 0) {
                size_t pos;
                int n = std::stoi(lower.substr(3), &pos);
                if (pos == lower.size() - 3 && n >= 0 && n <= 9) return VK_NUMPAD0 + n;
                return std::nullopt;
            }
            if (lower[0] == L'f') {
                size_t pos;
                int n = std::stoi(lower.substr(1), &pos);
                if (pos == lower.size() - 1 && n >= 1 && n <= 24) return VK_F1 + n - 1;
                return std::nullopt;
            }
            if (lower.rfind(L"0x", 0) == 0) {
                size_t pos;
                unsigned long n = std::stoul(lower.substr(2), &pos, 16);
                if (pos == lower.size() - 2 && n > 0 && n <= 0xFF) return (UINT) n;
                return std::nullopt;
            }
        } catch (const std::exception &) {
            return std::nullopt;
        }
        return std::nullopt;
    }
}

std::wstring modifiersToString(UINT modifiers) {
    std::wstring ret;
    for (const auto &m: modifierNames) {
        if (modifiers & m.modifier) {
            ret += m.name;
            ret += L"+";
        }
    }
    return ret;
}

std::wstring hotkeyToString(const Hotkey &hotkey) {
    if (hotkey.empty()) return L"";
    return modifiersToString(hotkey.modifiers) + keyName(hotkey.vk);
}

std::wstring hotkeyDisplayName(const Hotkey &hotkey) {
    if (hotkey.empty()) return L"";
    auto name = keyName(hotkey.vk);
    if (name.rfind(L"0x", 0) == 0) {
        auto scanCode = MapVirtualKeyW(hotkey.vk, MAPVK_VK_TO_VSC_EX);
        bool extended = (scanCode & 0xFF00) != 0;
        wchar_t buf[64];
        if (scanCode && GetKeyNameTextW((LONG) ((scanCode & 0xFF) << 16 | (extended ? 1 << 24 : 0)), buf, 64) > 0) {
            name = buf;
        }
    }
    return modifiersToString(hotkey.modifiers) + name;
}

std::optional<Hotkey> parseHotkey(const std::wstring &str) {
    if (str.empty()) return Hotkey{};

    std::vector<std::wstring> parts;
    size_t start = 0;
    while (true) {
        auto end = str.find(L'+', start);
        parts.push_back(str.substr(start, end - start));
        if (end == std::wstring::npos) break;
        start = end + 1;
    }

    Hotkey hotkey;
    for (size_t i = 0; i + 1 < parts.size(); i++) {
        auto lower = toLower(parts[i]);
        bool matched = false;
        for (const auto &m: modifierNames) {
            if (lower == toLower(m.name)) {
                hotkey.modifiers |= m.modifier;
                matched = true;
                break;
            }
        }
        if (!matched) return std::nullopt;
    }

    auto vk = parseKeyName(parts.back());
    if (!vk) return std::nullopt;
    hotkey.vk = *vk;
    return hotkey;
}
