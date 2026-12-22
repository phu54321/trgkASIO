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

//
// Created by whyask37 on 2023-12-21.
//

#ifndef TRGKASIO_DPIRAII_H
#define TRGKASIO_DPIRAII_H

#include <Windows.h>

/**
 * Sets the calling thread's DPI awareness for the scope, so that windows
 * created in it get that awareness without changing the host process.
 *
 * SetThreadDpiAwarenessContext requires Windows 10 1607. It is resolved at
 * runtime, so on older Windows this does nothing instead of failing to load.
 */
class DpiRAII {
public:
    explicit DpiRAII(DPI_AWARENESS_CONTEXT context = DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) {
        if (auto setContext = getSetThreadDpiAwarenessContext()) {
            _previousDpiContext = setContext(context);
        }
    }

    ~DpiRAII() {
        if (_previousDpiContext) {
            getSetThreadDpiAwarenessContext()(_previousDpiContext);
        }
    }

    DpiRAII(const DpiRAII &) = delete;

    DpiRAII &operator=(const DpiRAII &) = delete;

private:
    using SetThreadDpiAwarenessContextFn = DPI_AWARENESS_CONTEXT (WINAPI *)(DPI_AWARENESS_CONTEXT);

    static SetThreadDpiAwarenessContextFn getSetThreadDpiAwarenessContext() {
        static auto fn = reinterpret_cast<SetThreadDpiAwarenessContextFn>(
                GetProcAddress(GetModuleHandle(TEXT("user32.dll")), "SetThreadDpiAwarenessContext"));
        return fn;
    }

    DPI_AWARENESS_CONTEXT _previousDpiContext = nullptr;
};

#endif //TRGKASIO_DPIRAII_H
