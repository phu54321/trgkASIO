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

#pragma once

#include <Windows.h>
#include <system_error>

// Signals sent before a wait coalesce into one wakeup.
class AutoResetEvent {
public:
    AutoResetEvent() : _handle(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
        if (!_handle)
            throw std::system_error(GetLastError(), std::system_category(), "CreateEventW");
    }

    ~AutoResetEvent() { CloseHandle(_handle); }

    AutoResetEvent(const AutoResetEvent &) = delete;
    AutoResetEvent &operator=(const AutoResetEvent &) = delete;

    void signal() const { SetEvent(_handle); }
    DWORD wait_for(DWORD ms) const { return WaitForSingleObject(_handle, ms); }
    HANDLE handle() const { return _handle; }

private:
    HANDLE _handle;
};
