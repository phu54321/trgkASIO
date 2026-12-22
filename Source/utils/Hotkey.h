// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 2 of the License, or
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

#ifndef TRGKASIO_HOTKEY_H
#define TRGKASIO_HOTKEY_H

#include <Windows.h>
#include <optional>
#include <string>

/**
 * A global hotkey, in the form RegisterHotKey takes.
 * `vk == 0` means no hotkey.
 */
struct Hotkey {
    UINT modifiers = 0;  // MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_WIN
    UINT vk = 0;

    [[nodiscard]] bool empty() const { return vk == 0; }

    bool operator==(const Hotkey &other) const {
        return modifiers == other.modifiers && vk == other.vk;
    }
};

/**
 * Formats as e.g. "Ctrl+Alt+R", the form stored in the settings file.
 * Returns an empty string for an empty hotkey.
 */
std::wstring hotkeyToString(const Hotkey &hotkey);

/**
 * Parses the output of hotkeyToString. Modifier and key names are
 * case-insensitive. An empty string parses to an empty hotkey.
 * @return nullopt if the string is malformed.
 */
std::optional<Hotkey> parseHotkey(const std::wstring &str);

/**
 * Converts the value of a hotkey control (HKM_GETHOTKEY).
 * Backspace or Delete means "no hotkey".
 */
Hotkey hotkeyFromControlValue(WORD value);

/**
 * Converts to the value of a hotkey control (HKM_SETHOTKEY).
 * MOD_WIN is dropped since the control can't show it; the settings dialog has
 * a separate checkbox for it.
 */
WORD hotkeyToControlValue(const Hotkey &hotkey);

#endif //TRGKASIO_HOTKEY_H
