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


#ifndef TRGKASIO_DEVICEPICKERDIALOG_H
#define TRGKASIO_DEVICEPICKERDIALOG_H

#include <optional>
#include <string>
#include <Windows.h>
#include "DeviceList.h"
#include "pref/UserPref.h"

/**
 * Lets the user pick an extra output device.
 * @param value the current setting value, or empty; receives the choice
 * @param muted whether to mute the device on start; receives the choice
 * @return false if canceled
 */
bool pickDevice(HINSTANCE hInstance, HWND hWndParent, const DeviceList &devices, std::wstring *value, bool *muted);

#endif //TRGKASIO_DEVICEPICKERDIALOG_H
