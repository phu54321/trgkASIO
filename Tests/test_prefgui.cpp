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


// Drives the settings window through window messages, as a user would. Settings
// are read from and written to a temporary folder, never the user's own file.
// Devices here are made up, so the result doesn't depend on the computer's.
//
// The windows show up on the desktop, with a pause at each step to follow along.
// `--pause 0` runs at full speed.

#define CATCH_CONFIG_RUNNER
#define CATCH_CONFIG_EXTERNAL_INTERFACES

#include "catch.hpp"

#include <Windows.h>
#include <CommCtrl.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <thread>
#include <objbase.h>
#include "../Source/MessageWindow/MessageWindow.h"
#include "../Source/pref/UserPref.h"
#include "../Source/pref/UserPrefGUI.h"
#include "../Source/res/resource.h"
#include "../Source/utils/homeDirFilePath.h"
#include "../Source/utils/logger.h"
#include "../Source/utils/WASAPIUtils.h"
#include "../Source/utils/w32StringGetter.h"

// Defined by the DLL entry point, which tests don't link.
HINSTANCE g_hInstDLL;

namespace {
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

    const char *kSettings = R"({
        "language": "en", "channelCount": 2, "logLevel": "warn", "oldLogCount": 3,
        "deviceId": ["Main device", "Extra 1", "Extra 2"],
        "loopbackInputDevice": "Loopback device", "autoChangeOutputToLoopback": true,
        "loopbackVolume": 40,
        "resetHotkey": "Win+F12", "outputBackendOverride": {"Other device": "wasapi"}
    })";

    int g_pauseMs = 250;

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

    void notify(HWND hControl, int code) {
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
    std::vector<PendingPopup> g_pendingPopups;

    void CALLBACK handlePopup(HWND, UINT, UINT_PTR, DWORD) {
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

    /** The settings window, owned by a stand-in for the driver's message window. */
    class PrefWindow {
    public:
        explicit PrefWindow(const std::string &settings, const std::wstring &mainOutputId = {}) {
            writeSettings(settings);
            _hOwner = CreateWindow(TEXT("STATIC"), nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, g_hInstDLL, nullptr);
            SetWindowLongPtr(_hOwner, GWLP_USERDATA, (LONG_PTR) this);
            SetWindowLongPtr(_hOwner, GWLP_WNDPROC, (LONG_PTR) ownerProc);
            hWnd = createUserPrefEditDialog(g_hInstDLL, _hOwner, mainOutputId);
            REQUIRE(hWnd);
            pause();
        }

        ~PrefWindow() {
            if (IsWindow(hWnd)) DestroyWindow(hWnd);
            DestroyWindow(_hOwner);
        }

        /** Presses OK and returns the settings it saved. */
        UserPrefPtr save() {
            click(hWnd, IDOK);
            REQUIRE_FALSE(IsWindow(hWnd));
            REQUIRE(savedCount == 1);
            REQUIRE(removedCount == 1);
            return loadUserPref();
        }

        HWND hWnd = nullptr;
        int savedCount = 0;
        int removedCount = 0;

    private:
        static LRESULT CALLBACK ownerProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
            auto self = reinterpret_cast<PrefWindow *>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
            if (uMsg == WM_USER_PREF_SAVED) self->savedCount++;
            if (uMsg == WM_USER_REMOVEDLG) self->removedCount++;
            return DefWindowProc(hWnd, uMsg, wParam, lParam);
        }

        HWND _hOwner;
    };

    using Devices = std::vector<std::wstring>;
    using Backends = std::map<std::wstring, OutputBackend>;
}

/** Prints each test as it starts, to go with the windows. */
struct TestNamePrinter : Catch::TestEventListenerBase {
    using TestEventListenerBase::TestEventListenerBase;

    void testCaseStarting(const Catch::TestCaseInfo &info) override {
        printf("%s\n", info.name.c_str());
        fflush(stdout);
    }
};
CATCH_REGISTER_LISTENER(TestNamePrinter)

TEST_CASE("Saving without edits keeps every setting", "[prefgui]") {
    PrefWindow window(kSettings);
    auto pref = window.save();
    REQUIRE(pref->language == UiLanguage::English);
    REQUIRE(pref->channelCount == 2);
    REQUIRE(pref->logLevel == spdlog::level::warn);
    REQUIRE(pref->oldLogCount == 3);
    REQUIRE(pref->deviceIdList == Devices{L"Main device", L"Extra 1", L"Extra 2"});
    REQUIRE(pref->loopbackInputDevice == L"Loopback device");
    REQUIRE(pref->autoChangeOutputToLoopback);
    REQUIRE(pref->loopbackVolume == 40);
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

TEST_CASE("The main output is the first device", "[prefgui]") {
    PrefWindow window(kSettings);
    REQUIRE(comboText(window.hWnd, IDC_MAIN_OUTPUT) == L"Main device (not connected)");
    REQUIRE(listItems(window.hWnd, IDC_EXTRA_OUTPUTS) ==
            Devices{L"Extra 1 (not connected)", L"Extra 2 (not connected)"});
    selectCombo(window.hWnd, IDC_MAIN_OUTPUT, 0);
    REQUIRE(window.save()->deviceIdList == Devices{L"(default device)", L"Extra 1", L"Extra 2"});
}

TEST_CASE("The connection method belongs to the main output", "[prefgui]") {
    {
        PrefWindow window(kSettings);
        REQUIRE(comboSelection(window.hWnd, IDC_CONNECTION) == 0);
        selectCombo(window.hWnd, IDC_CONNECTION, 2);
        REQUIRE(window.save()->outputBackendOverride ==
                Backends{{L"Main device", OutputBackend::WdmKs}, {L"Other device", OutputBackend::WASAPI}});
    }
    PrefWindow window(readSettings());
    REQUIRE(comboSelection(window.hWnd, IDC_CONNECTION) == 2);
    selectCombo(window.hWnd, IDC_CONNECTION, 0);
    REQUIRE(window.save()->outputBackendOverride == Backends{{L"Other device", OutputBackend::WASAPI}});
}

TEST_CASE("Extra outputs can be added, changed and removed", "[prefgui]") {
    PrefWindow window(kSettings);
    auto hWnd = window.hWnd;
    REQUIRE_FALSE(isEnabled(hWnd, IDB_EXTRA_EDIT));
    REQUIRE_FALSE(isEnabled(hWnd, IDB_EXTRA_REMOVE));

    selectList(hWnd, IDC_EXTRA_OUTPUTS, 0);
    REQUIRE(isEnabled(hWnd, IDB_EXTRA_REMOVE));
    click(hWnd, IDB_EXTRA_REMOVE);
    REQUIRE_FALSE(isEnabled(hWnd, IDB_EXTRA_REMOVE));

    selectList(hWnd, IDC_EXTRA_OUTPUTS, 0);
    std::wstring current;
    withPopup(hWnd, [&] { click(hWnd, IDB_EXTRA_EDIT); }, [&](HWND hPicker) {
        current = comboText(hPicker, IDC_DEVICE);
        click(hPicker, IDCANCEL);
    });
    REQUIRE(current == L"Extra 2 (not connected)");

    std::wstring error;
    withPopup(hWnd, [&] { click(hWnd, IDB_EXTRA_ADD); }, [&](HWND hPicker) {
        error = messageBoxText(hPicker, [&] { click(hPicker, IDOK); });
        selectCombo(hPicker, IDC_DEVICE, 0);
        click(hPicker, IDOK);
    });
    REQUIRE(error == L"Select a device.");
    REQUIRE(window.save()->deviceIdList == Devices{L"Main device", L"Extra 2", L"(default device)"});
}

TEST_CASE("Extra outputs can be muted", "[prefgui]") {
    using Muted = std::set<std::wstring>;
    {
        PrefWindow window(kSettings);
        selectList(window.hWnd, IDC_EXTRA_OUTPUTS, 1);
        withPopup(window.hWnd, [&] { click(window.hWnd, IDB_EXTRA_EDIT); }, [&](HWND hPicker) {
            click(hPicker, IDC_MUTE_ON_START);
            click(hPicker, IDOK);
        });
        REQUIRE(listItems(window.hWnd, IDC_EXTRA_OUTPUTS) ==
                Devices{L"Extra 1 (not connected)", L"Extra 2 (not connected) (muted)"});
        auto pref = window.save();
        REQUIRE(pref->deviceIdList == Devices{L"Main device", L"Extra 1", L"Extra 2"});
        REQUIRE(pref->mutedOutputs == Muted{L"Extra 2"});
    }
    PrefWindow window(readSettings());
    selectList(window.hWnd, IDC_EXTRA_OUTPUTS, 1);
    bool checked = false;
    withPopup(window.hWnd, [&] { click(window.hWnd, IDB_EXTRA_EDIT); }, [&](HWND hPicker) {
        checked = IsDlgButtonChecked(GetParent(findControl(hPicker, IDC_MUTE_ON_START)), IDC_MUTE_ON_START);
        click(hPicker, IDC_MUTE_ON_START);
        click(hPicker, IDOK);
    });
    REQUIRE(checked);
    REQUIRE(window.save()->mutedOutputs.empty());
}

TEST_CASE("Each main output keeps its own connection method", "[prefgui]") {
    auto device = getDefaultOutputDevice();
    if (!device) {
        WARN("Skipped, as there is no output device");
        return;
    }
    PrefWindow window(kSettings);
    selectCombo(window.hWnd, IDC_CONNECTION, 1);
    // The default device stands for the device that is the default now.
    selectCombo(window.hWnd, IDC_MAIN_OUTPUT, 0);
    REQUIRE(comboSelection(window.hWnd, IDC_CONNECTION) == 0);
    selectCombo(window.hWnd, IDC_CONNECTION, 2);
    // The saved device isn't connected, so it is the last item.
    auto count = (int) SendMessage(findControl(window.hWnd, IDC_MAIN_OUTPUT), CB_GETCOUNT, 0, 0);
    selectCombo(window.hWnd, IDC_MAIN_OUTPUT, count - 1);
    REQUIRE(comboSelection(window.hWnd, IDC_CONNECTION) == 1);
    REQUIRE(window.save()->outputBackendOverride == Backends{{L"Main device", OutputBackend::WASAPI},
                                                             {L"Other device", OutputBackend::WASAPI},
                                                             {getDeviceId(device), OutputBackend::WdmKs}});
}

TEST_CASE("The default main output's connection is that of the device being played to", "[prefgui]") {
    PrefWindow window(R"json({"language": "en", "deviceId": ["(default device)"]})json", L"Playing device");
    REQUIRE(isEnabled(window.hWnd, IDC_CONNECTION));
    selectCombo(window.hWnd, IDC_CONNECTION, 2);
    auto pref = window.save();
    REQUIRE(pref->deviceIdList == Devices{L"(default device)"});
    REQUIRE(pref->outputBackendOverride == Backends{{L"Playing device", OutputBackend::WdmKs}});
}

TEST_CASE("Invalid input is reported and nothing is saved", "[prefgui]") {
    SECTION("No main output") {
        const std::string settings = R"({"language": "en", "deviceId": []})";
        PrefWindow window(settings);
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) == L"Select the main output.");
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
                L"The number of old logs must be between 0 and 99.");
        REQUIRE(readSettings() == kSettings);
    }
    SECTION("No loopback device") {
        PrefWindow window(R"({"language": "en"})");
        REQUIRE_FALSE(isEnabled(window.hWnd, IDC_LOOPBACK_INPUT_DEVICE));
        click(window.hWnd, IDC_LOOPBACK_INPUT_TOGGLE);
        REQUIRE(isEnabled(window.hWnd, IDC_LOOPBACK_INPUT_DEVICE));
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"Select the device that other programs play on.");
    }
    SECTION("Loopback volume") {
        PrefWindow window(kSettings);
        SetWindowText(findControl(window.hWnd, IDC_LOOPBACK_VOLUME), TEXT("101"));
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"The mixing volume must be between 0 and 100.");
        REQUIRE(readSettings() == kSettings);
    }
    SECTION("Loopback device that is the main output") {
        const std::string settings =
                R"({"language": "en", "deviceId": ["Main device"], "loopbackInputDevice": "Main device"})";
        PrefWindow window(settings);
        REQUIRE(messageBoxText(window.hWnd, [&] { click(window.hWnd, IDOK); }) ==
                L"Sound from other programs can't be taken from the main output. Select a different device.");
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
    auto press = [&](std::vector<BYTE> modifiers, WPARAM vk) {
        BYTE before[256], state[256] = {};
        GetKeyboardState(before);
        for (auto modifier: modifiers) state[modifier] = 0x80;
        SetKeyboardState(state);
        SendMessage(hHotkey, WM_KEYDOWN, vk, 0);
        SetKeyboardState(before);
        auto text = getWndText(hHotkey);
        pause();
        return text;
    };
    REQUIRE(getWndText(hHotkey) == L"Win+F12");
    REQUIRE(press({VK_CONTROL, VK_LWIN}, 'K') == L"Ctrl+Win+K");
    REQUIRE(press({VK_CONTROL}, VK_CONTROL) == L"Ctrl+");
    SendMessage(hHotkey, WM_KEYUP, VK_CONTROL, 0);
    REQUIRE(getWndText(hHotkey) == L"Ctrl+Win+K");
    SendMessage(hHotkey, WM_CHAR, 'x', 0);
    REQUIRE(getWndText(hHotkey) == L"Ctrl+Win+K");

    SECTION("Saved") {
        REQUIRE(window.save()->resetHotkey == Hotkey{MOD_CONTROL | MOD_WIN, 'K'});
    }
    SECTION("Cleared") {
        REQUIRE(press({}, VK_BACK) == L"None");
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
        selectCombo(window.hWnd, IDC_LANGUAGE, (int) UiLanguage::Korean);
        REQUIRE(window.save()->language == UiLanguage::Korean);
        REQUIRE(getResourceString(g_hInstDLL, IDS_CANCEL) == L"\uCDE8\uC18C");
    }
    PrefWindow window(readSettings());
    REQUIRE(getWndText(window.hWnd) == L"trgkASIO \uC124\uC815");
}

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

TEST_CASE("Every string exists in both languages with the same placeholders", "[prefgui]") {
    auto placeholders = [](const std::wstring &text) {
        std::wstring found;
        for (auto at = text.find(L'{'); at != std::wstring::npos; at = text.find(L'{', at + 1)) {
            found += text.substr(at, text.find(L'}', at) - at + 1);
        }
        return found;
    };
    for (UINT id = IDS_MENU; id <= IDS_ERROR_SAVE_SETTINGS; id++) {
        CAPTURE(id);
        setUiLanguage(UiLanguage::Korean);
        auto korean = getResourceString(g_hInstDLL, id);
        setUiLanguage(UiLanguage::English);
        auto english = getResourceString(g_hInstDLL, id);
        REQUIRE_FALSE(korean.empty());
        REQUIRE_FALSE(english.empty());
        REQUIRE(placeholders(korean) == placeholders(english));
    }
}

int main(int argc, char *argv[]) {
    g_hInstDLL = GetModuleHandle(nullptr);

    // A modal window that nothing closes would block forever.
    std::thread([] {
        Sleep(60'000);
        fprintf(stderr, "Timed out\n");
        fflush(stderr);
        TerminateProcess(GetCurrentProcess(), 1);
    }).detach();

    auto home = std::filesystem::temp_directory_path() /
                (L"trgkASIO_test_" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(home);
    setHomeDirForTest(home.wstring());

    if (FAILED(CoInitialize(nullptr))) return 1;
    mainlog = std::make_unique<spdlog::logger>("test");
    Catch::Session session;
    session.cli(session.cli() | Catch::clara::Opt(g_pauseMs, "ms")["--pause"]("pause at each step"));
    auto result = session.applyCommandLine(argc, argv);
    if (result == 0) result = session.run();
    CoUninitialize();

    std::error_code ignored;
    std::filesystem::remove(home / L"trgkASIO.json", ignored);
    std::filesystem::remove(home, ignored);
    return result;
}
