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
#include <fstream>

using namespace prefgui;

TEST_CASE("Saving without edits keeps every setting", "[prefgui]") {
    PrefWindow window(kSettings);
    auto pref = window.save();
    REQUIRE(pref->language == UiLanguage::English);
    REQUIRE(pref->channelCount == 2);
    REQUIRE(pref->logLevel == spdlog::level::warn);
    REQUIRE(pref->oldLogCount == 3);
    REQUIRE(pref->deviceIdList == Devices{L"Main device", L"Extra 1", L"Extra 2"});
    REQUIRE(pref->loopback.inputDevice == L"Loopback device");
    REQUIRE(pref->loopback.redirectDefaultOutput);
    REQUIRE(pref->loopback.volume == 40);
    REQUIRE(pref->resetHotkey == Hotkey{MOD_WIN, VK_F12});
    REQUIRE(pref->outputBackendOverride == Backends{{L"Other device", OutputBackend::WASAPI}});
}

TEST_CASE("Canceling saves nothing", "[prefgui]") {
    PrefWindow window(kSettings);
    selectCombo(window.hWnd, IDC_MAIN_OUTPUT, 0);
    click(window.hWnd, IDCANCEL);
    REQUIRE_FALSE(IsWindow(window.hWnd));
    REQUIRE(window.savedCount == 0);
    REQUIRE(window.removedCount == 1);
    REQUIRE(readSettings() == kSettings);
}

TEST_CASE("A failed save keeps the settings window open for retry", "[prefgui]") {
    PrefWindow window(kSettings);
    selectCombo(window.hWnd, IDC_MAIN_OUTPUT, 0);
    {
        // An open reader denies the rename until it closes.
        std::ifstream reader(settingsPath());
        REQUIRE(reader.is_open());
        auto message = messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); });
        REQUIRE(message.find(settingsPath().wstring()) != std::wstring::npos);
        REQUIRE(IsWindow(window.hWnd));
        REQUIRE(window.savedCount == 0);
        REQUIRE(window.removedCount == 0);
        REQUIRE(readSettings() == kSettings);
    }
    REQUIRE(window.save()->deviceIdList.front() == L"(default device)");
}

TEST_CASE("Invalid input is reported and nothing is saved", "[prefgui]") {
    SECTION("No main output") {
        const std::string settings = R"({"language": "en", "deviceId": []})";
        PrefWindow window(settings);
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) == L"Select a main output device.");
        REQUIRE(IsWindow(window.hWnd));
        REQUIRE(readSettings() == settings);
    }
    SECTION("Channel count, on the other tab") {
        PrefWindow window(kSettings);
        auto hChannels = findControl(window.hWnd, IDC_CHANNEL_COUNT);
        showTab(window.hWnd, 1);
        SetWindowText(hChannels, TEXT("9"));
        pause();
        showTab(window.hWnd, 0);
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"The channel count must be between 1 and 8.");
        REQUIRE(IsWindowVisible(hChannels));
        REQUIRE(readSettings() == kSettings);
    }
    SECTION("Old log count") {
        PrefWindow window(kSettings);
        showTab(window.hWnd, 1);
        SetWindowText(findControl(window.hWnd, IDC_OLD_LOG_COUNT), TEXT(""));
        pause();
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"You can keep between 0 and 99 previous log files.");
        REQUIRE(readSettings() == kSettings);
    }
    SECTION("No loopback device") {
        PrefWindow window(R"({"language": "en"})");
        REQUIRE_FALSE(isEnabled(window.hWnd, IDC_LOOPBACK_INPUT_DEVICE));
        click(window.hWnd, IDC_LOOPBACK_INPUT_TOGGLE);
        REQUIRE(isEnabled(window.hWnd, IDC_LOOPBACK_INPUT_DEVICE));
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"Select a playback device for other apps.");
    }
    SECTION("Loopback volume") {
        PrefWindow window(kSettings);
        SetWindowText(findControl(window.hWnd, IDC_LOOPBACK_VOLUME), TEXT("101"));
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"Set the volume for other apps between 0% and 100%.");
        REQUIRE(readSettings() == kSettings);
    }
    SECTION("Loopback device that is the main output") {
        const std::string settings =
                R"({"language": "en", "deviceId": ["Main device"], "loopbackInputDevice": "Main device"})";
        PrefWindow window(settings);
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"Select a different device for other apps. This device is already the main output.");
        REQUIRE(readSettings() == settings);
        // The default device can change, so it is left to the driver.
        selectCombo(window.hWnd, IDC_MAIN_OUTPUT, 0);
        REQUIRE(window.save()->deviceIdList == Devices{L"(default device)"});
    }
}

TEST_CASE("The hotkey box takes the pressed keys, with the Win key", "[prefgui]") {
    PrefWindow window(kSettings);
    auto hHotkey = findControl(window.hWnd, IDC_RESET_HOTKEY);
    SetFocus(hHotkey);
    auto sendKey = [&](std::vector<BYTE> modifiers, WPARAM vk, UINT message = WM_KEYDOWN) {
        BYTE before[256], state[256] = {};
        GetKeyboardState(before);
        for (auto modifier: modifiers) state[modifier] = 0x80;
        SetKeyboardState(state);
        SendMessage(hHotkey, message, vk, 0);
        SetKeyboardState(before);
        auto text = getWndText(hHotkey);
        pause();
        return text;
    };
    REQUIRE(getWndText(hHotkey) == L"Win+F12");
    REQUIRE(sendKey({VK_CONTROL, VK_LWIN}, 'K') == L"Ctrl+Win+K");
    REQUIRE(sendKey({VK_CONTROL}, VK_CONTROL) == L"Ctrl+");
    REQUIRE(sendKey({}, VK_CONTROL, WM_KEYUP) == L"Ctrl+Win+K");
    SendMessage(hHotkey, WM_CHAR, 'x', 0);
    REQUIRE(getWndText(hHotkey) == L"Ctrl+Win+K");

    SECTION("Saved") {
        REQUIRE(window.save()->resetHotkey == Hotkey{MOD_CONTROL | MOD_WIN, 'K'});
    }
    SECTION("Cleared") {
        REQUIRE(sendKey({}, VK_BACK) == L"None");
        REQUIRE(window.save()->resetHotkey.empty());
    }
    SECTION("Tab, Enter and Esc are left to the dialog") {
        for (WPARAM vk: {VK_TAB, VK_RETURN, VK_ESCAPE}) {
            MSG msg = {hHotkey, WM_KEYDOWN, vk};
            REQUIRE(SendMessage(hHotkey, WM_GETDLGCODE, vk, (LPARAM) &msg) == 0);
        }
    }
}

TEST_CASE("The language applies after saving", "[prefgui]") {
    {
        PrefWindow window(kSettings);
        REQUIRE(getWndText(window.hWnd) == L"trgkASIO Preferences");
        REQUIRE(getResourceString(g_hInstDLL, IDS_LANGUAGE) == L"Language");
        auto language = GetDlgItem(window.hWnd, IDC_LANGUAGE);
        REQUIRE(IsWindowVisible(language));
        RECT comboRect{}, tabRect{};
        GetWindowRect(language, &comboRect);
        GetWindowRect(GetDlgItem(window.hWnd, IDC_TAB), &tabRect);
        REQUIRE(comboRect.bottom <= tabRect.top);
        showTab(window.hWnd, 1);
        REQUIRE(IsWindowVisible(language));
        selectCombo(window.hWnd, IDC_LANGUAGE, (int) UiLanguage::Korean);
        REQUIRE(window.save()->language == UiLanguage::Korean);
        REQUIRE(getResourceString(g_hInstDLL, IDS_CANCEL) == L"\uCDE8\uC18C");
    }
    {
        PrefWindow window(readSettings());
        REQUIRE(getWndText(window.hWnd) == L"trgkASIO \uC124\uC815");
        REQUIRE(getResourceString(g_hInstDLL, IDS_LANGUAGE) == L"\uC5B8\uC5B4 / Language");
        selectCombo(window.hWnd, IDC_LANGUAGE, (int) UiLanguage::Japanese);
        REQUIRE(window.save()->language == UiLanguage::Japanese);
    }
    PrefWindow window(readSettings());
    REQUIRE(getWndText(window.hWnd) == L"trgkASIO \u306E\u8A2D\u5B9A");
    REQUIRE(getResourceString(g_hInstDLL, IDS_LANGUAGE) == L"\u8A00\u8A9E / Language");
    REQUIRE(comboText(window.hWnd, IDC_LANGUAGE) == L"\u65E5\u672C\u8A9E");
}

TEST_CASE("Every string exists in all languages with the same placeholders", "[prefgui]") {
    auto placeholders = [](const std::wstring &text) {
        std::wstring found;
        for (auto at = text.find(L'{'); at != std::wstring::npos; at = text.find(L'{', at + 1)) {
            found += text.substr(at, text.find(L'}', at) - at + 1);
        }
        return found;
    };
    for (UINT id = IDS_MENU; id <= IDS_ERROR_SAVE_SETTINGS; id++) {
        CAPTURE(id);
        setUiLanguage(UiLanguage::English);
        auto english = getResourceString(g_hInstDLL, id);
        REQUIRE_FALSE(english.empty());
        for (auto language: {UiLanguage::Korean, UiLanguage::Japanese}) {
            setUiLanguage(language);
            auto translated = getResourceString(g_hInstDLL, id);
            REQUIRE_FALSE(translated.empty());
            REQUIRE(placeholders(translated) == placeholders(english));
        }
    }
    setUiLanguage(UiLanguage::English);
}
