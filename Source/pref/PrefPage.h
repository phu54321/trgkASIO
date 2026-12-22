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


#ifndef TRGKASIO_PREFPAGE_H
#define TRGKASIO_PREFPAGE_H

#include "../res/resource.h"
#include "../utils/LayoutDialog.h"
#include "DeviceList.h"
#include "UserPref.h"

/** What the pages of the settings window share. */
struct PrefEditState {
    PrefEditState(HINSTANCE hInstance, UserPref saved, std::wstring mainOutputId)
            : devices(hInstance), saved(std::move(saved)), mainOutputId(std::move(mainOutputId)) {}

    DeviceList devices;
    // The settings as loaded.
    const UserPref saved;
    // The device the driver plays to, or empty if it isn't running here.
    const std::wstring mainOutputId;
};

/** A tab of the settings window. */
class PrefPage : public LayoutDialog {
public:
    PrefPage(HINSTANCE hInstance, PrefEditState &state) : LayoutDialog(hInstance), _state(state) {}

    /**
     * Writes the page's settings to `pref`.
     * @param hInvalid receives the control with an invalid value
     * @return an error message, or empty if everything is valid
     */
    virtual std::wstring apply(UserPref *pref, HWND *hInvalid) = 0;

protected:
    // The settings window sizes and places the pages.
    void arrange() override {}

    PrefEditState &_state;
};

#endif //TRGKASIO_PREFPAGE_H
