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


#ifndef TRGKASIO_HOTKEYBOX_H
#define TRGKASIO_HOTKEYBOX_H

#include <Windows.h>
#include <string>
#include "Hotkey.h"

/**
 * Turns an edit control into a box that takes the key combination pressed in it.
 * Unlike the hotkey common control, it takes the Win key too. Backspace or
 * Delete clears it. Tab, Enter and Esc keep working as in any dialog.
 * @param hotkey shown at first and changed as the user presses keys; must outlive the control
 * @param noneText shown for an empty hotkey
 */
void makeHotkeyBox(HWND hEdit, Hotkey *hotkey, std::wstring noneText);

/**
 * Enters `hotkey` as if it was pressed in the box. A registered hotkey reaches its
 * window as WM_HOTKEY and never the box, so that window passes it on with this.
 * @return false if `hWnd` is not a hotkey box
 */
bool enterHotkey(HWND hWnd, const Hotkey &hotkey);

#endif //TRGKASIO_HOTKEYBOX_H
