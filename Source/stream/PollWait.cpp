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

#include "PollWait.h"
#include "PollClock.h"
#include "audioOutputs/AudioOutput.h"
#include "logging/logger.h"
#include "utils/AutoResetEvent.h"
#include "utils/accurateTime.h"
#include "utils/raiiUtils.h"

#include <algorithm>
#include <cmath>

PollWait::PollWait(AutoResetEvent &wakeEvent) : _wakeEvent(wakeEvent) {
    // Wake at the poll deadline instead of the next 1 ms tick.
    HANDLE timer = CreateWaitableTimerExW(
            nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (timer) {
        _timer = make_autoclose(timer);
    } else {
        mainlog->warn("[PollWait] High resolution timer unavailable ({}), "
                      "waking every 1ms", GetLastError());
    }
}

void PollWait::waitForOutputEvent(PollClock &clock, AudioOutput &output, HANDLE event) {
    // Some hosts close the stream when their callbacks stop, so the
    // timer calls the host while the events are missing.
    const double deadline = clock.outputDeadline();
    auto waitMs = (DWORD) std::clamp(std::ceil((deadline - accurateTime()) * 1000), 0.0, 1000.0);
    // Other outputs signal _wakeEvent too, which only wakes the loop.
    HANDLE handles[2] = {event, _wakeEvent.handle()};
    if (WaitForMultipleObjects(2, handles, FALSE, waitMs) == WAIT_OBJECT_0) {
        if (clock.stalled())
            mainlog->info("[PollWait] Main output events are back");
        const bool needsCallback = output.hostClockTick();
        clock.outputEvent(accurateTime(), needsCallback);
    } else if (double silence = clock.checkOutputTimeout(accurateTime()); silence > 0) {
        mainlog->warn("[PollWait] No main output event for {:.1f}ms, "
                      "calling the host on the timer", silence * 1000);
    }
}

void PollWait::waitForTimer(const PollClock &clock) {
    // Relative due time in 100ns units; zero would mean an absolute time.
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG) ((clock.nextPollTime() - accurateTime()) * 1e7);
    if (due.QuadPart >= 0) return;

    if (_timer && SetWaitableTimer(_timer.get(), &due, 0, nullptr, nullptr, FALSE)) {
        HANDLE handles[2] = {_wakeEvent.handle(), _timer.get()};
        WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    } else {
        _wakeEvent.wait_for(1);
    }
}
