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
#include <avrt.h>
#include <mmsystem.h>
#include <optional>
#include <string>
#include <spdlog/fmt/xchar.h>
#include "logging/logger.h"

// MMCSS registration belongs to the calling thread. Playback can run without it.
class ProAudioThreadRegistration {
public:
    explicit ProAudioThreadRegistration(const std::wstring &name) {
        DWORD taskIndex = 0;
        _handle = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);
        if (!_handle) {
            const auto error = GetLastError();
            mainlog->warn(L"{} AvSetMmThreadCharacteristics failed ({}), thread priority {}",
                          name, error, GetThreadPriority(GetCurrentThread()));
        } else {
            mainlog->debug(L"{} Joined MMCSS Pro Audio (task index {}, thread priority {})",
                           name, taskIndex, GetThreadPriority(GetCurrentThread()));
        }
    }

    ~ProAudioThreadRegistration() {
        if (_handle) AvRevertMmThreadCharacteristics(_handle);
    }

    ProAudioThreadRegistration(const ProAudioThreadRegistration &) = delete;
    ProAudioThreadRegistration &operator=(const ProAudioThreadRegistration &) = delete;

private:
    HANDLE _handle;
};

class ScopedTimerResolution {
public:
    ScopedTimerResolution() {
        TIMECAPS caps{};
        auto result = timeGetDevCaps(&caps, sizeof(caps));
        if (result != TIMERR_NOERROR) {
            mainlog->warn("timeGetDevCaps failed ({})", result);
            return;
        }
        result = timeBeginPeriod(caps.wPeriodMin);
        if (result != TIMERR_NOERROR) {
            mainlog->warn("timeBeginPeriod({}) failed ({})", caps.wPeriodMin, result);
            return;
        }
        _period = caps.wPeriodMin;
        mainlog->debug("timeBeginPeriod({})", *_period);
    }

    ~ScopedTimerResolution() {
        if (_period) timeEndPeriod(*_period);
    }

    ScopedTimerResolution(const ScopedTimerResolution &) = delete;
    ScopedTimerResolution &operator=(const ScopedTimerResolution &) = delete;

private:
    std::optional<UINT> _period;
};
