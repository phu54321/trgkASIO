// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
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
#include "../Source/utils/DialogLayout.h"
#include <CommCtrl.h>

namespace {
    struct TestWindow {
        HWND hWnd = CreateWindow(TEXT("STATIC"), nullptr, WS_POPUP, 0, 0, 400, 400, nullptr, nullptr, nullptr, nullptr);

        ~TestWindow() { DestroyWindow(hWnd); }

        RECT rectOf(HWND hChild) const {
            RECT rect;
            GetWindowRect(hChild, &rect);
            MapWindowPoints(nullptr, hWnd, (POINT *) &rect, 2);
            return rect;
        }
    };
}

TEST_CASE("DialogLayout stacks a column inside the margin", "[layout]") {
    TestWindow window;
    DialogLayout layout(window.hWnd, 10);
    layout.setDpi(96);
    auto first = layout.listBox(DialogLayout::kRoot, 1, {8, 0, false, 0, 50});
    auto second = layout.listBox(DialogLayout::kRoot, 2, {8, 20, false, 0, 30});

    REQUIRE(layout.arrange(300) == 10 + 50 + 8 + 30 + 10);
    auto a = window.rectOf(first), b = window.rectOf(second);
    REQUIRE((a.left == 10 && a.top == 10 && a.right == 290 && a.bottom == 60));
    REQUIRE((b.left == 30 && b.top == 68 && b.right == 290 && b.bottom == 98));
}

TEST_CASE("DialogLayout gives the rest of a row to the filling item", "[layout]") {
    TestWindow window;
    DialogLayout layout(window.hWnd);
    layout.setDpi(96);
    auto row = layout.row(DialogLayout::kRoot, {});
    auto list = layout.listBox(row, 1, {0, 0, true, 0, 60});
    auto side = layout.listBox(row, 2, {5, 0, false, 40, 20, false, true});

    REQUIRE(layout.arrange(200) == 60);
    auto a = window.rectOf(list), b = window.rectOf(side);
    REQUIRE((a.left == 0 && a.right == 155));
    REQUIRE((b.left == 160 && b.right == 200 && b.top == 0));
}

TEST_CASE("DialogLayout grows notes that wrap", "[layout]") {
    TestWindow window;
    DialogLayout layout(window.hWnd);
    layout.setDpi(96);
    layout.note(DialogLayout::kRoot, L"several words that don't fit on a single narrow line", {});

    auto wide = layout.arrange(1000);
    REQUIRE(wide > 0);
    REQUIRE(layout.arrange(100) >= 3 * wide);
}

TEST_CASE("DialogLayout scales with DPI", "[layout]") {
    TestWindow window;
    DialogLayout layout(window.hWnd, 10);
    layout.listBox(DialogLayout::kRoot, 1, {8, 0, false, 0, 50});
    layout.setDpi(192);
    REQUIRE(layout.arrange(600) == 2 * (10 + 50 + 10));
}

TEST_CASE("DialogLayout keeps the width of a right-aligned item", "[layout]") {
    TestWindow window;
    DialogLayout layout(window.hWnd);
    layout.setDpi(96);
    DialogLayout::Options options;
    options.width = 40;
    options.height = 20;
    options.alignRight = true;
    auto item = layout.listBox(DialogLayout::kRoot, 1, options);
    layout.arrange(200);
    auto rect = window.rectOf(item);
    REQUIRE((rect.left == 160 && rect.right == 200));
}

TEST_CASE("DialogLayout makes a nested column as wide as its widest item", "[layout]") {
    TestWindow window;
    DialogLayout layout(window.hWnd);
    layout.setDpi(96);
    auto row = layout.row(DialogLayout::kRoot, {});
    auto list = layout.listBox(row, 1, {0, 0, true, 0, 60});
    auto column = layout.column(row, {});
    auto narrow = layout.button(column, 2, L"OK", {});
    auto wide = layout.button(column, 3, L"A button with a long text", {});

    layout.arrange(400);
    auto a = window.rectOf(list), b = window.rectOf(narrow), c = window.rectOf(wide);
    REQUIRE((c.right == 400 && c.right - c.left > 76));
    REQUIRE((b.left == c.left && b.right == c.right));
    REQUIRE(a.right == b.left - 8);
}
