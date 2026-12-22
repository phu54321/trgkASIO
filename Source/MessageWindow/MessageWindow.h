// Copyright (C) 2023 Hyunwoo Park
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

#include <Windows.h>
#include <mutex>
#include <functional>
#include <map>
#include <memory>
#include "../utils/homeDirFilePath.h"
#include "../utils/Hotkey.h"

class MessageWindowImpl;

const int WM_USER_REMOVEDLG = WM_USER + 12;
// Sent to the parent by the preference dialog after it saves the settings file.
const int WM_USER_PREF_SAVED = WM_USER + 14;

// WM_COMMAND id of the tray menu item that opens the preference dialog.
const int MENU_PREFERENCE = 0x101;

class MessageWindow {
public:
    MessageWindow();

    ~MessageWindow();

    /**
     * Thread-safe and doesn't block; the tooltip changes shortly after.
     * Longer text is cut at 127 characters.
     */
    void setTrayTooltip(const tstring &msg);

    /**
     * Shows a Windows notification from the tray icon. Thread-safe and doesn't
     * block. The message is cut at 255 characters. A notification whose title
     * was shown in the last 30 seconds is dropped, so a failure that repeats
     * on every reset shows once.
     */
    void showTrayNotification(const tstring &title, const tstring &message);

    /**
     * Handler for the tray menu reset item, also called after the preference
     * dialog saves. Called on the message window thread.
     */
    void setResetHandler(std::function<void()> onReset);

    /**
     * Registers `hotkey` as a global hotkey, replacing any previous one.
     * An empty hotkey unregisters it. `onPressed` is called on the message
     * window thread. Registration fails if another application holds the
     * same hotkey, which is logged.
     */
    void setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed);

    /** Tells settings windows opened from now on which device the driver plays to. Thread-safe. */
    void setMainOutput(const std::wstring &deviceId);

    /** Opens the settings window, as the tray menu does. Thread-safe and doesn't block. */
    void openSettings();

private:
    std::unique_ptr<MessageWindowImpl> _pImpl;
};
