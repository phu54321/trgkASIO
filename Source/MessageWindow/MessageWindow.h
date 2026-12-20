// Copyright (C) 2023 Hyunwoo Park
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
// Sent (not posted) to the parent by the preference dialog after it saves.
// lParam: const UserPref *, valid only during the call.
const int WM_USER_PREF_SAVED = WM_USER + 14;

class MessageWindow {
public:
    MessageWindow();

    ~MessageWindow();

    void setTrayTooltip(const tstring &msg);

    /**
     * Handler for the tray menu reset item. Called on the message window thread.
     */
    void setResetHandler(std::function<void()> onReset);

    /**
     * Registers `hotkey` as a global hotkey, replacing any previous one.
     * An empty hotkey unregisters it. `onPressed` is called on the message
     * window thread. Registration fails if another application holds the
     * same hotkey, which is logged. Saving a new hotkey in the preference
     * dialog registers it again with the same `onPressed`.
     */
    void setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed);

private:
    std::unique_ptr<MessageWindowImpl> _pImpl;
};
