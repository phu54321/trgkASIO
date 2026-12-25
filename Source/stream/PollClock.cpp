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

#include "PollClock.h"

#include <algorithm>

namespace {
    // Allow for device jitter, but resume callbacks before hosts such as
    // beatoraja close the stream after about 25 ms without a callback.
    constexpr double kHostClockLateSec = 0.008;
    constexpr double kMaxCatchUpSec = 0.1;
}

PollClock::PollClock(double start, double interval) : _lastPoll(start), _interval(interval) {}

void PollClock::pollStarted() {
    _pending = false;
}

double PollClock::outputDeadline() const {
    return nextPollTime() + (_stalled ? 0 : kHostClockLateSec);
}

void PollClock::resetOutput() {
    _stalled = false;
}

void PollClock::outputEvent(double now, bool needsCallback) {
    _stalled = false;
    _lastPoll = now;
    _pending = needsCallback;
}

double PollClock::checkOutputTimeout(double now) {
    if (now < outputDeadline()) return 0;
    if (_stalled) {
        checkTimer(now);
        return 0;
    }

    const double silence = now - _lastPoll;
    _stalled = true;
    _lastPoll = now; // Don't catch up on time spent waiting for the event.
    _pending = true;
    return silence;
}

void PollClock::checkTimer(double now) {
    if (now < nextPollTime()) return;
    // Preserve the cadence across small delays, but never replay a whole
    // sleep interval as a burst of callbacks.
    _lastPoll = std::max(nextPollTime(), now - kMaxCatchUpSec);
    _pending = true;
}
