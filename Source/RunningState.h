/*  trgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of trgkASIO.

    trgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    trgkASIO is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with trgkASIO; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/


#ifndef TRGKASIO_RUNNINGSTATE_H
#define TRGKASIO_RUNNINGSTATE_H

#include <Windows.h>
#include "AsioHost.h"
#include "pref/UserPref.h"
#include "utils/WASAPIUtils.h"
#include "MessageWindow/MessageWindow.h"
#include "OutputGraph.h"
#include "utils/SynchronizedClock.h"
#include <atomic>
#include <thread>
#include <mutex>
#include <tracy/Tracy.hpp>

/**
 * Driver state between ASIO start() and stop().
 *
 * Owns the OutputGraph (the output devices and additional sources, opened on
 * construction and replaced on hard reset), the tray icon, and the poll thread. The poll thread
 * pulls one buffer from the host per ASIO buffer period, mixes in the
 * additional sources and pushes the result to the outputs that have started.
 *
 * Must not outlive `host`. Destruction stops the poll thread first,
 * then releases outputs and sources.
 */
class RunningState {
public:
    /**
     * @throws AppException if an output device cannot be opened.
     */
    RunningState(const StreamConfig &config, AsioHost &host);

    ~RunningState();

    void signalOutputReady();

    /**
     * Thread-safe. A reset thread closes every output, reloads the settings
     * file and opens the outputs again. The main output reopens the same
     * device, by ID; the other targets are resolved again from the settings,
     * so changes to them take effect. The additional sources are created again
     * from the settings too, and the reset hotkey and log level are applied.
     * The channel count stays as it was.
     * Devices that can't be opened are skipped. Meanwhile the poll thread keeps
     * calling the host on its timer and drops what it pulls.
     */
    void requestHardReset();

    /**
     * Mean fill, in frames, that the poll thread holds the main output's ring
     * buffer at right before each buffer event. `takeFrames` is what the main
     * output's buffer event takes (AudioOutput::takeFrames()).
     */
    static double mainRingFillTarget(long bufferSize, long takeFrames, int sampleRate);

    /**
     * Expected frames from a bufferSwitch to the main output playing the first
     * frame the host wrote in it, once the ring buffer fill holds its target.
     * `queuedAtTake` is AudioOutput::queuedAtTake(). Excludes the hardware's
     * own latency.
     */
    static double expectedOutputLatency(long bufferSize, long takeFrames, long queuedAtTake, int sampleRate);

private:
    void signalStop();

    /**
     * Shows the stream format, and the main output latency once measured,
     * in the tray tooltip.
     */
    void updateTrayTooltip(const OutputGraph &graph, std::optional<double> latencyFrames);

    /**
     * Runs on the reset thread, which owns `previous` and the settings until it returns.
     * @return the graph that replaces `previous`
     */
    std::unique_ptr<OutputGraph> hardReset(std::unique_ptr<OutputGraph> previous);

    const StreamConfig _config;
    // Loaded on construction and on hard reset, with the channel count from _config.
    UserPrefPtr _pref;
    AsioHost &_host;
    std::atomic<bool> _hardResetRequested = false;
    // Started and joined by the poll thread. Sets _resetGraph, then _resetDone.
    std::thread _resetThread;
    std::unique_ptr<OutputGraph> _resetGraph;
    std::atomic<bool> _resetDone = false;

    // Clock-related variables
    SynchronizedClock _clock;
    std::mutex _clockStateLock;
    // Set by the host's outputReady for the latest bufferSwitch, and before the first.
    bool _isOutputReady = true;
    bool _pollStop = false;


    std::thread _pollThread;

    MessageWindow _msgWindow;
    // Used by the poll thread once it runs. Null while the reset thread
    // replaces it, and after the stream stops.
    std::unique_ptr<OutputGraph> _graph;

    static void threadProc(RunningState *state);
};

#endif //TRGKASIO_RUNNINGSTATE_H
