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


#ifndef TRGKASIO_DEVICELIST_H
#define TRGKASIO_DEVICELIST_H

#include <Windows.h>
#include <string>
#include <vector>

/** The setting value for the Windows default output. */
constexpr wchar_t kDefaultDevice[] = L"(default device)";

/**
 * The connected output devices, for showing device settings to the user.
 * A setting holds a device's ID, its friendly name, or kDefaultDevice.
 */
class DeviceList {
public:
    struct Device {
        std::wstring id;
        std::wstring name;
    };

    /** Lists the devices connected now. */
    explicit DeviceList(HINSTANCE hInstance);

    /** @return nullptr if `value` is not a connected device, or is kDefaultDevice */
    const Device *find(const std::wstring &value) const;

    /** What the user sees for a setting value. */
    std::wstring label(const std::wstring &value) const;

    /**
     * Fills a combo box with the devices and selects `current`. A `current` that
     * isn't connected is listed too, so it can be kept.
     * @param current empty for no selection
     * @return the setting value of each item
     */
    std::vector<std::wstring> fillCombo(HWND hCombo, const std::wstring &current, bool withDefault) const;

private:
    bool nameIsUnique(const std::wstring &name) const;

    HINSTANCE _hInstance;
    std::vector<Device> _devices;
};

/** The value of the selected item, or empty if nothing is selected. */
std::wstring selectedValue(HWND hCombo, const std::vector<std::wstring> &values);

#endif //TRGKASIO_DEVICELIST_H
