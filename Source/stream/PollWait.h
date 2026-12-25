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
#include <memory>

class AudioOutput;
class AutoResetEvent;
class PollClock;

// Used by the poll thread with the clock state lock released.
// The shared wake event can interrupt either wait without a host callback.
class PollWait {
public:
    explicit PollWait(AutoResetEvent &wakeEvent);

    void waitForOutputEvent(PollClock &clock, AudioOutput &output, HANDLE event);
    void waitForTimer(const PollClock &clock);

private:
    AutoResetEvent &_wakeEvent;
    std::shared_ptr<void> _timer;
};
