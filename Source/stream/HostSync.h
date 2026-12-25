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

#include <mutex>

class AutoResetEvent;

/**
 * Tells the poll thread when the host has filled its block, and when to stop.
 * Every signal also wakes `wakeEvent`, which must outlive this.
 */
class HostSync {
public:
    explicit HostSync(AutoResetEvent &wakeEvent);

    // Thread-safe.
    void signalOutputReady();
    void signalStop();
    bool stopRequested() const;

    /** Call right before the bufferSwitch whose outputReady is awaited next. */
    void clearOutputReady();

    /**
     * Blocks until the host has signalled outputReady since the last clear.
     * Doesn't clear it: the block may be waited for again when the poll thread
     * goes from the main output's events to the timer.
     * @return false if the stream is stopping
     */
    bool waitOutputReady();

private:
    AutoResetEvent &_wakeEvent;
    mutable std::mutex _lock;
    // Set before the first bufferSwitch too, as there is nothing to wait for.
    bool _outputReady = true;
    bool _stop = false;
};
