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

#include "OutputGraph.h"
#include "pref/UserPref.h"
#include <atomic>
#include <memory>
#include <thread>

class AutoResetEvent;
class MessageWindow;

/**
 * Opens the outputs, and reopens them with freshly loaded settings on request.
 * Owns the current settings, and applies the language, log level and reset
 * hotkey in them. The channel count stays as it was on start-up.
 *
 * Reopening the devices takes up to hundreds of milliseconds, and some hosts
 * close the stream when their callbacks stop for that long. So a reset thread
 * does it: startIfRequested() takes the poll thread's graph, leaving null, and
 * applyIfDone() puts the new one in its place.
 *
 * Except for request(), only the poll thread may call this once it runs. It
 * must call waitAndApply() before it ends.
 */
class OutputResetter {
public:
    /**
     * Only keeps a reference to `msgWindow`, which may be constructed later.
     * The hotkey handler set in it calls this, so destroy `msgWindow` first.
     * @throws AppException if the settings file can't be parsed.
     */
    OutputResetter(const StreamConfig &config, AutoResetEvent &wakeEvent, MessageWindow &msgWindow);

    std::unique_ptr<OutputGraph> openInitial();

    /** Thread-safe. Requests made during a reset start another one after it. */
    void request();

    void startIfRequested(std::unique_ptr<OutputGraph> &graph);

    /** @return whether `graph` was replaced */
    bool applyIfDone(std::unique_ptr<OutputGraph> &graph);

    /** Finishes a running reset, if any. */
    void waitAndApply(std::unique_ptr<OutputGraph> &graph);

private:
    /** Runs on the reset thread, which owns `previous` and the settings until it returns. */
    std::unique_ptr<OutputGraph> reset(std::unique_ptr<OutputGraph> previous);

    const StreamConfig &_config;
    AutoResetEvent &_wakeEvent;
    MessageWindow &_msgWindow;
    UserPrefSnapshot _pref;

    std::atomic<bool> _requested = false;
    // Sets _newGraph, then _done.
    std::thread _thread;
    std::unique_ptr<OutputGraph> _newGraph;
    std::atomic<bool> _done = false;
};
