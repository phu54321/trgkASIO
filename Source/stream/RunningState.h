/*  trgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of trgkASIO.

    trgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3 of the License, or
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
#include "devices/AudioDevices.h"
#include "ui/tray/MessageWindow.h"
#include "HostSync.h"
#include "OutputGraph.h"
#include "OutputResetter.h"
#include "utils/AutoResetEvent.h"
#include <memory>
#include <optional>
#include <thread>
#include <tracy/Tracy.hpp>

/**
 * Driver state between ASIO start() and stop().
 *
 * Owns the OutputGraph (the output devices and additional sources, opened on
 * construction and replaced by OutputResetter), the tray icon, and the poll thread. The poll thread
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

    // Start once the host can route outputReady to this instance.
    void start();

    void signalOutputReady();

    /** Opens the settings window. Saving in it reopens the outputs. */
    void openSettings() { _msgWindow.openSettings(); }

private:
    void threadProc();

    /**
     * Shows the stream format, and the main output latency once measured,
     * in the tray tooltip.
     */
    void updateTrayTooltip(const OutputGraph &graph, std::optional<double> latencyFrames);

    const StreamConfig _config;
    AsioHost &_host;

    AutoResetEvent _wakeEvent;
    HostSync _hostSync{_wakeEvent};

    // Outlives _msgWindow, whose thread may still be calling request().
    OutputResetter _resetter;
    MessageWindow _msgWindow;

    std::thread _pollThread;
    // Used by the poll thread once it runs. Null while _resetter
    // replaces it, and after the stream stops.
    std::unique_ptr<OutputGraph> _graph;
};

#endif //TRGKASIO_RUNNINGSTATE_H
