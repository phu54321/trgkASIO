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

// Scheduling state owned by the poll thread. All times are monotonic seconds.
class PollClock {
public:
    PollClock(double start, double interval);

    bool shouldPoll() const { return _pending; }
    void pollStarted();

    double lastPollTime() const { return _lastPoll; }
    double nextPollTime() const { return _lastPoll + _interval; }

    double outputDeadline() const;

    bool stalled() const { return _stalled; }

    // Reopening the output must not discard a timer callback already due.
    void resetOutput();

    void outputEvent(double now, bool needsCallback);

    // Returns the silence duration only when switching to timer fallback.
    double checkOutputTimeout(double now);

    void checkTimer(double now);

private:
    double _lastPoll;
    const double _interval;
    bool _pending = true;
    bool _stalled = false;
};
