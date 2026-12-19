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

#include "catch.hpp"
#include "../Source/utils/Hotkey.h"
#include <CommCtrl.h>

TEST_CASE("Hotkey formats to string", "[hotkey]") {
    REQUIRE(hotkeyToString(Hotkey{}) == L"");
    REQUIRE(hotkeyToString({MOD_CONTROL | MOD_ALT, 'R'}) == L"Ctrl+Alt+R");
    REQUIRE(hotkeyToString({MOD_SHIFT | MOD_CONTROL, VK_F12}) == L"Ctrl+Shift+F12");
    REQUIRE(hotkeyToString({MOD_WIN, VK_NUMPAD5}) == L"Win+Num5");
    REQUIRE(hotkeyToString({0, VK_PAUSE}) == L"0x13");
}

TEST_CASE("Hotkey parses its own format", "[hotkey]") {
    for (auto hotkey: {Hotkey{}, Hotkey{MOD_CONTROL | MOD_ALT, 'R'}, Hotkey{MOD_SHIFT, VK_F1},
                       Hotkey{MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN, '7'}, Hotkey{0, VK_PAUSE},
                       Hotkey{MOD_ALT, VK_NUMPAD0}}) {
        auto parsed = parseHotkey(hotkeyToString(hotkey));
        REQUIRE(parsed.has_value());
        REQUIRE(*parsed == hotkey);
    }
}

TEST_CASE("Hotkey parsing is case-insensitive", "[hotkey]") {
    auto parsed = parseHotkey(L"ctrl+ALT+r");
    REQUIRE(parsed.has_value());
    REQUIRE(*parsed == Hotkey{MOD_CONTROL | MOD_ALT, 'R'});
}

TEST_CASE("Hotkey parsing rejects malformed strings", "[hotkey]") {
    REQUIRE(!parseHotkey(L"Ctrl+").has_value());
    REQUIRE(!parseHotkey(L"Ctrl+Foo+R").has_value());
    REQUIRE(!parseHotkey(L"Ctrl+RR").has_value());
    REQUIRE(!parseHotkey(L"F25").has_value());
    REQUIRE(!parseHotkey(L"Num10").has_value());
    REQUIRE(!parseHotkey(L"0x100").has_value());
    REQUIRE(!parseHotkey(L"0xZZ").has_value());
}

TEST_CASE("Hotkey converts to and from the hotkey control value", "[hotkey]") {
    Hotkey hotkey{MOD_CONTROL | MOD_SHIFT, 'K'};
    WORD value = hotkeyToControlValue(hotkey);
    REQUIRE(value == MAKEWORD('K', HOTKEYF_CONTROL | HOTKEYF_SHIFT));
    REQUIRE(hotkeyFromControlValue(value) == hotkey);

    REQUIRE(hotkeyToControlValue(Hotkey{}) == 0);
    REQUIRE(hotkeyFromControlValue(0).empty());
}

TEST_CASE("Backspace and Delete in the hotkey control mean no hotkey", "[hotkey]") {
    REQUIRE(hotkeyFromControlValue(MAKEWORD(VK_BACK, 0)).empty());
    REQUIRE(hotkeyFromControlValue(MAKEWORD(VK_DELETE, HOTKEYF_CONTROL)).empty());
}
