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
#include "MessageWindow/MessageWindow.h"
#include "pref/UserPrefGUI.h"
#include "utils/homeDirFilePath.h"
#include "utils/w32StringGetter.h"
#include <CommCtrl.h>
#include <fstream>
#include <sstream>

namespace prefgui {
    std::filesystem::path settingsPath() {
        return homeDirFilePath(TEXT("trgkASIO.json"));
    }

    void writeSettings(const std::string &json) {
        std::ofstream(settingsPath(), std::ios::binary) << json;
    }

    std::string readSettings() {
        std::stringstream content;
        content << std::ifstream(settingsPath(), std::ios::binary).rdbuf();
        return content.str();
    }

    const char kSettings[] = R"({
        "language": "en", "channelCount": 2, "logLevel": "warn", "oldLogCount": 3,
        "deviceId": ["Main device", "Extra 1", "Extra 2"],
        "loopback": {"inputDevice": "Loopback device", "redirectDefaultOutput": true, "volume": 40},
        "resetHotkey": "Win+F12", "outputBackendOverride": {"Other device": "wasapi"}
    })";

    int g_pauseMs = 0;

    /** Lets the windows draw, and the person watching see it. */
    void pause() {
        auto end = GetTickCount64() + g_pauseMs;
        do {
            MSG msg;
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            if (g_pauseMs) Sleep(10);
        } while (GetTickCount64() < end);
    }

    HWND findControl(HWND hWnd, int id) {
        struct Search {
            int id;
            HWND found;
        } search{id, nullptr};
        EnumChildWindows(hWnd, [](HWND hChild, LPARAM lParam) -> BOOL {
            auto &search = *reinterpret_cast<Search *>(lParam);
            if (GetDlgCtrlID(hChild) != search.id) return TRUE;
            search.found = hChild;
            return FALSE;
        }, (LPARAM) &search);
        REQUIRE(search.found);
        return search.found;
    }

    void click(HWND hWnd, int id) {
        auto hButton = findControl(hWnd, id);
        SetFocus(hButton);
        pause();
        SendMessage(hButton, BM_CLICK, 0, 0);
    }

    static void notify(HWND hControl, int code) {
        SendMessage(GetParent(hControl), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hControl), code), (LPARAM) hControl);
        pause();
    }

    void selectCombo(HWND hWnd, int id, int index) {
        auto hCombo = findControl(hWnd, id);
        REQUIRE(SendMessage(hCombo, CB_SETCURSEL, index, 0) == index);
        notify(hCombo, CBN_SELCHANGE);
    }

    void selectList(HWND hWnd, int id, int index) {
        auto hList = findControl(hWnd, id);
        REQUIRE(SendMessage(hList, LB_SETCURSEL, index, 0) != LB_ERR);
        notify(hList, LBN_SELCHANGE);
    }

    std::vector<std::wstring> listItems(HWND hWnd, int id) {
        auto hList = findControl(hWnd, id);
        std::vector<std::wstring> items;
        for (int i = 0; i < SendMessage(hList, LB_GETCOUNT, 0, 0); i++) {
            items.push_back(ListBox_GetWString(hList, i));
        }
        return items;
    }

    int comboSelection(HWND hWnd, int id) {
        return (int) SendMessage(findControl(hWnd, id), CB_GETCURSEL, 0, 0);
    }

    std::wstring comboText(HWND hWnd, int id) {
        return getWndText(findControl(hWnd, id));
    }

    bool isEnabled(HWND hWnd, int id) {
        return IsWindowEnabled(findControl(hWnd, id));
    }

    void showTab(HWND hWnd, int index) {
        auto hTab = findControl(hWnd, IDC_TAB);
        SendMessage(hTab, TCM_SETCURSEL, index, 0);
        NMHDR header = {hTab, IDC_TAB, (UINT) TCN_SELCHANGE};
        SendMessage(hWnd, WM_NOTIFY, IDC_TAB, (LPARAM) &header);
        pause();
    }

    struct PendingPopup {
        HWND hOwner;
        std::function<void(HWND)> handler;
    };
    static std::vector<PendingPopup> g_pendingPopups;

    static void CALLBACK handlePopup(HWND, UINT, UINT_PTR, DWORD) {
        if (g_pendingPopups.empty()) return;
        auto hPopup = GetWindow(g_pendingPopups.back().hOwner, GW_ENABLEDPOPUP);
        if (!hPopup || hPopup == g_pendingPopups.back().hOwner || !IsWindowVisible(hPopup)) return;
        auto handler = std::move(g_pendingPopups.back().handler);
        g_pendingPopups.pop_back();
        handler(hPopup);
    }

    /**
     * Runs `action`, which blocks on a modal window of `hOwner`, and calls
     * `handler` with that window. The handler has to close it.
     */
    void withPopup(HWND hOwner, const std::function<void()> &action, std::function<void(HWND)> handler) {
        auto pending = g_pendingPopups.size();
        g_pendingPopups.push_back({hOwner, std::move(handler)});
        auto timer = SetTimer(nullptr, 0, 10, handlePopup);
        action();
        KillTimer(nullptr, timer);
        bool handled = g_pendingPopups.size() == pending;
        g_pendingPopups.resize(pending);
        // CHECK, as an exception can't cross the window procedures that called this.
        CHECK(handled);
    }

    /** Runs `action`, closes the message box it shows, and returns its text. */
    std::wstring messageBoxText(HWND hOwner, const std::function<void()> &action) {
        std::wstring text;
        withPopup(hOwner, action, [&](HWND hBox) {
            text = getWndText(GetDlgItem(hBox, 0xFFFF));
            pause();
            // The only button of an MB_OK box is IDCANCEL, not IDOK.
            SendMessage(hBox, WM_CLOSE, 0, 0);
        });
        return text;
    }

    PrefWindow::PrefWindow(const std::string &settings, const std::wstring &mainOutputId) {
        writeSettings(settings);
        _hOwner = CreateWindow(TEXT("STATIC"), nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, g_hInstDLL, nullptr);
        SetWindowLongPtr(_hOwner, GWLP_USERDATA, (LONG_PTR) this);
        SetWindowLongPtr(_hOwner, GWLP_WNDPROC, (LONG_PTR) ownerProc);
        hWnd = createUserPrefEditDialog(g_hInstDLL, _hOwner, mainOutputId);
        REQUIRE(hWnd);
        pause();
    }

    PrefWindow::~PrefWindow() {
        if (IsWindow(hWnd)) DestroyWindow(hWnd);
        DestroyWindow(_hOwner);
    }

    /** Presses OK and returns the settings it saved. */
    UserPrefPtr PrefWindow::save() {
        click(hWnd, IDOK);
        REQUIRE_FALSE(IsWindow(hWnd));
        REQUIRE(savedCount == 1);
        REQUIRE(removedCount == 1);
        return loadUserPref();
    }

    LRESULT CALLBACK PrefWindow::ownerProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        auto self = reinterpret_cast<PrefWindow *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
        if (uMsg == WM_USER_PREF_SAVED) self->savedCount++;
        if (uMsg == WM_USER_REMOVEDLG) self->removedCount++;
        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }
}
