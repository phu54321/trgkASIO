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


#include "DeviceList.h"
#include "../res/resource.h"
#include "../wasapi/WASAPIUtils.h"
#include "../utils/w32StringGetter.h"
#include <algorithm>
#include <spdlog/fmt/fmt.h>
#include <spdlog/fmt/xchar.h>
#include <windowsx.h>

DeviceList::DeviceList(HINSTANCE hInstance) : _hInstance(hInstance) {
    for (const auto &device: getIMMDeviceList()) {
        _devices.push_back({getDeviceId(device), getDeviceFriendlyName(device)});
    }
}

const DeviceList::Device *DeviceList::find(const std::wstring &value) const {
    for (const auto &device: _devices) {
        if (device.id == value || device.name == value) return &device;
    }
    return nullptr;
}

bool DeviceList::nameIsUnique(const std::wstring &name) const {
    return std::count_if(_devices.begin(), _devices.end(), [&](auto &d) { return d.name == name; }) == 1;
}

std::wstring DeviceList::label(const std::wstring &value) const {
    if (value == kDefaultDevice) return getResourceString(_hInstance, IDS_DEFAULT_DEVICE);
    auto device = find(value);
    if (!device) return fmt::format(fmt::runtime(getResourceString(_hInstance, IDS_NOT_CONNECTED)), value);
    return nameIsUnique(device->name) ? device->name : device->name + L" " + device->id;
}

std::vector<std::wstring> DeviceList::fillCombo(HWND hCombo, const std::wstring &current, bool withDefault) const {
    std::vector<std::wstring> values;
    if (withDefault) values.emplace_back(kDefaultDevice);

    auto currentDevice = find(current);
    for (const auto &device: _devices) {
        // The current value stays as it is, whether an ID or a name.
        if (&device == currentDevice) values.push_back(current);
        else values.push_back(nameIsUnique(device.name) ? device.name : device.id);
    }
    if (!current.empty() && std::find(values.begin(), values.end(), current) == values.end()) {
        values.push_back(current);
    }

    ComboBox_ResetContent(hCombo);
    for (const auto &value: values) {
        SendMessageW(hCombo, CB_ADDSTRING, 0, (LPARAM) label(value).c_str());
    }
    auto selected = std::find(values.begin(), values.end(), current);
    ComboBox_SetCurSel(hCombo, selected == values.end() ? -1 : (int) (selected - values.begin()));
    return values;
}

std::wstring selectedValue(HWND hCombo, const std::vector<std::wstring> &values) {
    auto index = ComboBox_GetCurSel(hCombo);
    return index == CB_ERR ? std::wstring() : values[index];
}
