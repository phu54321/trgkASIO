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

#pragma once

#include "pref/UserPref.h"
#include "res/resource.h"
#include <filesystem>
#include <functional>

extern HINSTANCE g_hInstDLL;

namespace prefgui {
    extern int g_pauseMs;
    extern const char kSettings[];
    using Devices = std::vector<std::wstring>;
    using Backends = std::map<std::wstring, OutputBackend>;

    std::filesystem::path settingsPath();
    void writeSettings(const std::string &json);
    std::string readSettings();
    void pause();
    HWND findControl(HWND hWnd, int id);
    void click(HWND hWnd, int id);
    void selectCombo(HWND hWnd, int id, int index);
    void selectList(HWND hWnd, int id, int index);
    std::vector<std::wstring> listItems(HWND hWnd, int id);
    int comboSelection(HWND hWnd, int id);
    std::wstring comboText(HWND hWnd, int id);
    bool isEnabled(HWND hWnd, int id);
    void showTab(HWND hWnd, int index);
    void withPopup(HWND hOwner, const std::function<void()> &action, std::function<void(HWND)> handler);
    std::wstring messageBoxText(HWND hOwner, const std::function<void()> &action);

    /** The settings window, owned by a stand-in for the driver's message window. */
    class PrefWindow {
    public:
        explicit PrefWindow(const std::string &settings, const std::wstring &mainOutputId = {});
        ~PrefWindow();
        UserPrefPtr save();

        HWND hWnd = nullptr;
        int savedCount = 0;
        int removedCount = 0;

    private:
        static LRESULT CALLBACK ownerProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
        HWND _hOwner;
    };
}
