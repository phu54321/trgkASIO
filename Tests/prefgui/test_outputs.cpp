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
#include "utils/WASAPIUtils.h"

using namespace prefgui;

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
