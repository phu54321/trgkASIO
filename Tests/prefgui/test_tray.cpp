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

#include "../catch.hpp"
#include "PrefWindow.h"
#include "utils/w32StringGetter.h"
#include "MessageWindow/MessageWindow.h"
#include "wasapi/WASAPIUtils.h"
#include <atomic>

using namespace prefgui;

/** The settings window as the tray menu opens it, on the message window's own thread. */
struct TrayPrefWindow {
    TrayPrefWindow() {
        writeSettings(kSettings);
        messageWindow = std::make_unique<MessageWindow>();

        // Another process, such as a running game, can have the same window.
        DWORD threadId = 0, processId = 0;
        do {
            hMessageWindow = FindWindowEx(HWND_MESSAGE, hMessageWindow, TEXT("TrgkASIOMessageWindow"), nullptr);
            REQUIRE(hMessageWindow);
            threadId = GetWindowThreadProcessId(hMessageWindow, &processId);
        } while (processId != GetCurrentProcessId());

        SendMessage(hMessageWindow, WM_COMMAND, MENU_PREFERENCE, 0);
        EnumThreadWindows(threadId, [](HWND hWnd, LPARAM lParam) -> BOOL {
            if (getWndText(hWnd) != L"trgkASIO Preferences") return TRUE;
            *reinterpret_cast<HWND *>(lParam) = hWnd;
            return FALSE;
        }, (LPARAM) &hWnd);
        REQUIRE(hWnd);
        pause();
    }

    std::unique_ptr<MessageWindow> messageWindow;
    HWND hMessageWindow = nullptr;
    HWND hWnd = nullptr;
};

TEST_CASE("The window opened from the tray menu lists the connected devices", "[prefgui]") {
    TrayPrefWindow window;
    // Besides the devices, the default device and the saved one that isn't connected.
    auto count = SendMessage(findControl(window.hWnd, IDC_MAIN_OUTPUT), CB_GETCOUNT, 0, 0);
    click(window.hWnd, IDCANCEL);
    REQUIRE(count == (LRESULT) getIMMDeviceList().size() + 2);
}

TEST_CASE("Opening the settings again keeps the one window", "[prefgui]") {
    TrayPrefWindow window;
    auto windowCount = [&] {
        int count = 0;
        EnumThreadWindows(GetWindowThreadProcessId(window.hWnd, nullptr), [](HWND hWnd, LPARAM lParam) -> BOOL {
            if (getWndText(hWnd) == L"trgkASIO Preferences") ++*reinterpret_cast<int *>(lParam);
            return TRUE;
        }, (LPARAM) &count);
        return count;
    };

    ShowWindow(window.hWnd, SW_MINIMIZE);
    SendMessage(window.hMessageWindow, WM_COMMAND, MENU_PREFERENCE, 0);
    REQUIRE(windowCount() == 1);
    REQUIRE(!IsIconic(window.hWnd));

    // It opens again once closed.
    click(window.hWnd, IDCANCEL);
    REQUIRE(windowCount() == 0);
    SendMessage(window.hMessageWindow, WM_COMMAND, MENU_PREFERENCE, 0);
    REQUIRE(windowCount() == 1);
}

TEST_CASE("The registered hotkey can be entered again instead of resetting", "[prefgui]") {
    TrayPrefWindow window;
    std::atomic<int> resetCount = 0;
    // Nothing is registered, so the test doesn't take a hotkey from the user.
    window.messageWindow->setResetHotkey({}, [&] { resetCount++; });
    auto pressRegistered = [&] {
        SendMessage(window.hMessageWindow, WM_HOTKEY, 1, MAKELPARAM(MOD_CONTROL, VK_F12));
        pause();
    };

    auto hHotkey = findControl(window.hWnd, IDC_RESET_HOTKEY);
    SendMessage(hHotkey, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(5, 5));
    SendMessage(hHotkey, WM_LBUTTONUP, 0, MAKELPARAM(5, 5));
    pressRegistered();
    REQUIRE(getWndText(hHotkey) == L"Ctrl+F12");
    REQUIRE(resetCount == 0);

    SendMessage(window.hWnd, WM_NEXTDLGCTL, (WPARAM) findControl(window.hWnd, IDC_MAIN_OUTPUT), TRUE);
    pressRegistered();
    REQUIRE(resetCount == 1);
    click(window.hWnd, IDCANCEL);
    // Before resetCount goes away.
    window.messageWindow.reset();
}
