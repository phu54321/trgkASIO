/*  TrgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of TrgkASIO.

    TrgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3 of the License, or
    (at your option) any later version.

    TrgkASIO is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with TrgkASIO; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/

#include "RunningState.h"
#include "MixLevel.h"
#include "OutputLatency.h"
#include "PollClock.h"
#include "PollWait.h"
#include "logging/logger.h"
#include "utils/ProAudioThreadRegistration.h"
#include "utils/raiiUtils.h"
#include "logging/EventPerSecondCounter.h"
#include <spdlog/spdlog.h>

#include "utils/accurateTime.h"
#include "devices/AudioDevices.h"
#include "utils/w32StringGetter.h"
#include "res/resource.h"
#include <spdlog/fmt/xchar.h>
#include <tracy/Tracy.hpp>

using namespace std::chrono_literals;

extern HINSTANCE g_hInstDLL;

RunningState::RunningState(const StreamConfig &config, AsioHost &host)
        : _config(config), _host(host), _resetter(_config, _wakeEvent, _msgWindow) {
    ZoneScoped;

    _graph = _resetter.openInitial();
    updateTrayTooltip(*_graph, std::nullopt);

    _msgWindow.setResetHandler([this] { _resetter.request(); });
}

void RunningState::start() {
    _pollThread = std::thread(&RunningState::threadProc, this);
}

RunningState::~RunningState() {
    ZoneScoped;
    _msgWindow.setResetHandler(nullptr);
    _msgWindow.setResetHotkey(Hotkey{}, nullptr);
    _hostSync.signalStop();
    if (_pollThread.joinable()) _pollThread.join();

    // The outputs hold _wakeEvent.
    _graph = nullptr;
}


void RunningState::updateTrayTooltip(const OutputGraph &graph, std::optional<double> latencyFrames) {
    double msPerFrame = 1000.0 / _config.sampleRate;
    auto line = [](UINT stringID, const auto &... args) {
        return fmt::format(fmt::runtime(getResourceString(g_hInstDLL, stringID)), args...);
    };
    auto tooltip = line(IDS_TOOLTIP_SAMPLE_RATE, _config.sampleRate);
    if (auto &mainOutput = graph.mainOutput()) {
        auto outputBufferSize = mainOutput->deviceBufferFrames();
        tooltip += L"\n" + line(IDS_TOOLTIP_BUFFERS, _config.bufferSize, _config.bufferSize * msPerFrame,
                                mainOutput->backendName(), outputBufferSize, outputBufferSize * msPerFrame);
        if (latencyFrames) {
            tooltip += L"\n" + line(IDS_TOOLTIP_LATENCY, *latencyFrames, *latencyFrames * msPerFrame);
        }
    } else {
        tooltip += L"\n" + line(IDS_TOOLTIP_NO_OUTPUT);
    }
    _msgWindow.setTrayTooltip(tooltip);
}

void RunningState::signalOutputReady() {
    ZoneScoped;
    _hostSync.signalOutputReady();
}

void RunningState::threadProc() {
    ComInitializer comInitializer;

    auto bufferSize = _config.bufferSize;

    std::vector<std::vector<int32_t>> outputBuffer(_config.channelCount);
    for (auto &buf: outputBuffer) {
        buf.resize(_config.bufferSize);
    }

    ProAudioThreadRegistration mmcss(L"[RunningState::threadProc]");
    ScopedTimerResolution timerResolution;

    const double pollInterval = static_cast<double>(bufferSize) / _config.sampleRate;
    PollClock pollClock(accurateTime(), pollInterval);

    OutputLatency latency(_config.sampleRate, *mainlog);
    EventPerSecondCounter mainLoopCounter{L"[RunningState::threadProc] main loop", 10};
    EventPerSecondCounter pollInputCounter{L"[RunningState::threadProc] ASIO input polling", 10};
    int64_t currentOutputFrame = 0;

    PollWait pollWait(_wakeEvent);

    while (true) {
        if (_resetter.applyIfDone(_graph)) {
            updateTrayTooltip(*_graph, std::nullopt);
            latency.reset(currentOutputFrame);
            pollClock.resetOutput();
        }
        // The host's blocks are dropped until the new graph arrives.
        _resetter.startIfRequested(_graph);
        OutputGraph *graph = _graph.get();

        // The main output's events pace the host while it runs; the poll timer
        // stands in otherwise.
        std::shared_ptr<AudioOutput> mainOutput = graph ? graph->mainOutput() : nullptr;
        if (mainOutput && !mainOutput->startHostClock()) {
            _msgWindow.showTrayNotification(
                    getResourceString(g_hInstDLL, IDS_NOTIFY_OFF_TITLE),
                    fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_CANNOT_START)),
                                graph->mainDeviceName(), mainOutput->backendName()));
        }
        if (mainOutput && mainOutput->needsReopen()) {
            _msgWindow.showTrayNotification(
                    getResourceString(g_hInstDLL, IDS_NOTIFY_STOPPED_TITLE),
                    fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_STOPPED)),
                                graph->mainDeviceName(), mainOutput->backendName()));
            _resetter.request();
        }
        HANDLE hostClock = mainOutput ? mainOutput->hostClockEvent() : nullptr;
        if (!hostClock) pollClock.resetOutput();

        if (auto mean = latency.update(mainOutput.get())) {
            updateTrayTooltip(*graph, mean);
        }
        mainLoopCounter.tick();

        if (!pollClock.shouldPoll() && !_hostSync.stopRequested()) {
            if (hostClock) {
                pollWait.waitForOutputEvent(pollClock, *mainOutput, hostClock);
            } else {
                pollWait.waitForTimer(pollClock);
            }
        }

        // Timer event
        if (_hostSync.stopRequested()) break;
        else if (pollClock.shouldPoll()) {
            ZoneScopedN("[RunningState::threadProc] _shouldPoll");
            pollInputCounter.tick();

            // A main output that paces the host takes the block the host fills
            // in this bufferSwitch, as soon as it signals outputReady, which saves
            // a period over taking the one from the previous bufferSwitch.
            bool sameBlock = hostClock != nullptr;
            double hostTime = 0;
            {
                ZoneScopedN("[RunningState::threadProc] _shouldPoll - Polling ASIO data");
                if (!sameBlock) {
                    if (!_hostSync.waitOutputReady()) break;
                    hostTime = _host.readBuffer(outputBuffer);
                }
                _hostSync.clearOutputReady();
                pollClock.pollStarted();
                _host.switchBuffer();
                if (sameBlock) {
                    if (!_hostSync.waitOutputReady()) break;
                    hostTime = _host.readBuffer(outputBuffer);
                }
                hostToMixLevel(outputBuffer);
            }

            // Add additional sources
            if (graph) graph->renderSources(currentOutputFrame, &outputBuffer);

            // TODO: add additional processing

            mixToOutputLevel(outputBuffer);

            // Output
            {
                ZoneScopedN("[RunningState::threadProc] _shouldPoll - Pushing outputs");
                if (graph) graph->pushSamples(outputBuffer, hostTime);
            }
            currentOutputFrame += bufferSize;

            if (mainOutput) latency.logBufferLatency(*mainOutput, currentOutputFrame);
        }

        if (!hostClock) {
            const double now = accurateTime();
            mainlog->trace("checkPollTimer: current {:.6f} last {:.6f} interval {:.6f}",
                           now, pollClock.lastPollTime(), pollInterval);
            pollClock.checkTimer(now);
            if (pollClock.shouldPoll()) mainlog->trace("shouldPoll = true");
        }
        Sleep(0);
    }

    _resetter.waitAndApply(_graph);
}
