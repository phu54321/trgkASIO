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
#include "logging/logger.h"
#include "utils/intervalBlock.h"
#include "utils/raiiUtils.h"
#include "logging/EventPerSecondCounter.h"
#include <spdlog/spdlog.h>
#include <algorithm>
#include <cmath>
#include <utility>
#include <avrt.h>
#include <timeapi.h>
#include <mmsystem.h>


#include "audioOutputs/OutputRing.h"
#include "utils/AppException.h"
#include "utils/accurateTime.h"
#include "devices/AudioDevices.h"
#include "utils/w32StringGetter.h"
#include "res/resource.h"
#include <spdlog/fmt/xchar.h>
#include <tracy/Tracy.hpp>

using namespace std::chrono_literals;

extern HINSTANCE g_hInstDLL;

namespace {
    // How often the tray tooltip shows the main output's latency.
    constexpr double kLatencyUpdateSec = 1;
    // A main output event this late past its period hands the host's callbacks to
    // the poll timer until the events come back. Well past the events' jitter of
    // a few milliseconds; with small buffers, well within the ~25ms without
    // callbacks after which beatoraja closed its stream.
    constexpr double kHostClockLateSec = 0.008;
    // The poll timer makes up for this much missed time at most. After the PC
    // sleeps, it would otherwise call the host at full speed for all that time.
    constexpr double kMaxCatchUpSec = 0.1;

    /**
     * Loads the settings file, keeping `channelCount` whatever the file says.
     * The host sized its buffers for the channel count the driver started with.
     * @throws AppException if the file can't be parsed.
     */
    UserPrefSnapshot loadUserPrefWithChannelCount(int channelCount) {
        auto pref = loadUserPref();
        if (pref->channelCount != channelCount) {
            mainlog->warn("[RunningState] Channel count changed to {}. "
                          "Restart the ASIO application to apply it.", pref->channelCount);
            pref->channelCount = channelCount;
        }
        return pref;
    }
}

RunningState::RunningState(const StreamConfig &config, AsioHost &host)
        : _config(config), _host(host) {
    ZoneScoped;

    _pref = loadUserPrefWithChannelCount(config.channelCount);
    // Opening the outputs may notify the user.
    setUiLanguage(_pref->language);
    _graph = std::make_unique<OutputGraph>(_config, _pref, _wakeEvent, _msgWindow, nullptr);
    updateTrayTooltip(*_graph, std::nullopt);

    _msgWindow.setResetHandler([this] { requestHardReset(); });
    _msgWindow.setResetHotkey(_pref->resetHotkey, [this] { requestHardReset(); });
}

void RunningState::start() {
    _pollThread = std::thread(RunningState::threadProc, this);
}

RunningState::~RunningState() {
    ZoneScoped;
    _msgWindow.setResetHandler(nullptr);
    _msgWindow.setResetHotkey(Hotkey{}, nullptr);
    signalStop();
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

void RunningState::requestHardReset() {
    _hardResetRequested = true;
    _wakeEvent.signal();
}

std::unique_ptr<OutputGraph> RunningState::hardReset(std::unique_ptr<OutputGraph> previous) {
    ZoneScoped;
    mainlog->info("[RunningState::hardReset] Reopening outputs");
    const auto &outputs = previous->outputs();
    for (size_t i = 0; i < outputs.size(); i++) {
        if (outputs[i]) {
            mainlog->info("  - output #{} started: {}", i, outputs[i]->started());
        } else {
            mainlog->info("  - output #{} not open", i);
        }
    }

    double startTime = accurateTime();

    try {
        _pref = loadUserPrefWithChannelCount(_config.channelCount);
    } catch (AppException &e) {
        mainlog->error("[RunningState::hardReset] Cannot reload settings: {}. Using the current ones.", e.what());
    }
    mainlog->set_level(_pref->logLevel);
    _msgWindow.setResetHotkey(_pref->resetHotkey, [this] { requestHardReset(); });
    setUiLanguage(_pref->language);

    auto graph = std::make_unique<OutputGraph>(_config, _pref, _wakeEvent, _msgWindow, std::move(previous));
    updateTrayTooltip(*graph, std::nullopt);

    const auto &opened = graph->outputs();
    mainlog->info("[RunningState::hardReset] Done in {:.1f}ms, {} of {} output(s) open",
                  (accurateTime() - startTime) * 1000,
                  std::count_if(opened.begin(), opened.end(), [](auto &o) { return o != nullptr; }),
                  opened.size());
    return graph;
}

void RunningState::signalOutputReady() {
    ZoneScoped;
    {
        std::unique_lock lock(_clockStateLock);
        _isOutputReady = true;
    }
    _wakeEvent.signal();
}

void RunningState::signalStop() {
    ZoneScoped;
    {
        std::unique_lock lock(_clockStateLock);
        _pollStop = true;
    }
    _wakeEvent.signal();
}

void RunningState::threadProc(RunningState *state) {
    ComInitializer comInitializer;

    auto bufferSize = state->_config.bufferSize;

    std::vector<std::vector<int32_t>> outputBuffer(state->_config.channelCount);
    for (auto &buf: outputBuffer) {
        buf.resize(state->_config.bufferSize);
    }

// Ask MMCSS to temporarily boost the runThread priority
// to reduce the possibility of glitches while we play.
    DWORD taskIndex = 0;
    AvSetMmThreadCharacteristics(TEXT("Pro Audio"), &taskIndex);

    TIMECAPS tcaps;
    timeGetDevCaps(&tcaps, sizeof(tcaps));
    timeBeginPeriod(tcaps.wPeriodMin);
    mainlog->debug("timeBeginPeriod({})", tcaps.wPeriodMin);

    double lastPollTime = accurateTime();
    const double pollInterval = (double) state->_config.bufferSize / state->_config.sampleRate;
    bool shouldPoll = true;

    IntervalBlock latencyUpdateBlock(kLatencyUpdateSec);
    std::optional<double> latencyMean;
    double latencyMaxSinceLog = 0;

    IntervalBlock intervalLogBlock(10);
    EventPerSecondCounter mainLoopCounter{L"[RunningState::threadProc] main loop", 10};
    EventPerSecondCounter pollInputCounter{L"[RunningState::threadProc] ASIO input polling", 10};
    int64_t currentOutputFrame = 0;

    // Wakes the loop at the poll deadline itself rather than on the next 1ms tick.
    auto pollTimer = make_autoclose(CreateWaitableTimerExW(
            nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS));
    if (!pollTimer) {
        mainlog->warn("[RunningState::threadProc] High resolution timer unavailable ({}), "
                      "waking every 1ms", GetLastError());
    }

    // Frames pushed before the main output was (re)opened. Its played count starts from 0.
    int64_t mainOutputBaseFrame = 0;
    // The main output drives the host's callbacks, but its events stopped coming.
    bool hostClockStalled = false;

    while (true) {
        if (state->_resetThread.joinable() && state->_resetDone) {
            state->_resetThread.join();
            state->_graph = std::move(state->_resetGraph);
            mainOutputBaseFrame = currentOutputFrame;
            latencyMean.reset();
            latencyMaxSinceLog = 0;
            hostClockStalled = false;
        }
        if (!state->_resetThread.joinable() && state->_hardResetRequested.exchange(false)) {
            // Reopening the devices takes up to hundreds of milliseconds, and some
            // hosts close the stream when their callbacks stop for that long. The
            // graph goes to the reset thread, and the host's blocks are dropped
            // until it comes back.
            state->_resetDone = false;
            state->_resetThread = std::thread([state, previous = std::move(state->_graph)]() mutable {
                ComInitializer comInitializer;
                state->_resetGraph = state->hardReset(std::move(previous));
                state->_resetDone = true;
            });
        }
        OutputGraph *graph = state->_graph.get();

        // The main output's events pace the host while it runs; the poll timer
        // stands in otherwise.
        std::shared_ptr<AudioOutput> mainOutput = graph ? graph->mainOutput() : nullptr;
        if (mainOutput && !mainOutput->startHostClock()) {
            state->_msgWindow.showTrayNotification(
                    getResourceString(g_hInstDLL, IDS_NOTIFY_OFF_TITLE),
                    fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_CANNOT_START)),
                                graph->mainDeviceName(), mainOutput->backendName()));
        }
        if (mainOutput && mainOutput->needsReopen()) {
            state->_msgWindow.showTrayNotification(
                    getResourceString(g_hInstDLL, IDS_NOTIFY_STOPPED_TITLE),
                    fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_STOPPED)),
                                graph->mainDeviceName(), mainOutput->backendName()));
            state->requestHardReset();
        }
        HANDLE hostClock = mainOutput ? mainOutput->hostClockEvent() : nullptr;
        if (!hostClock) hostClockStalled = false;

        if (latencyUpdateBlock.due() && mainOutput) {
            if (auto buffered = mainOutput->takeBufferedBeforeLoad()) {
                latencyMean = buffered->latencyMean;
                latencyMaxSinceLog = std::max(latencyMaxSinceLog, buffered->latencyMax.value_or(0));
                if (latencyMean) state->updateTrayTooltip(*graph, latencyMean);
            }
        }

        if (intervalLogBlock.due() && mainOutput) {
            double msPerFrame = 1000.0 / state->_config.sampleRate;
            if (latencyMean) {
                mainlog->debug("[RunningState::threadProc] Main output latency from the host's buffer, "
                              "excluding hardware: "
                              "mean {:.2f}ms ({:.0f} frames), max {:.2f}ms since the last report",
                              *latencyMean * msPerFrame, *latencyMean, latencyMaxSinceLog * msPerFrame);
            }
            latencyMaxSinceLog = 0;
        }
        mainLoopCounter.tick();

        std::unique_lock lock(state->_clockStateLock);
        if (!shouldPoll && !state->_pollStop) {
            lock.unlock();
            if (hostClock) {
                // Some hosts close the stream when their callbacks stop, so the
                // timer calls the host while the events are missing.
                double deadline = lastPollTime + pollInterval + (hostClockStalled ? 0 : kHostClockLateSec);
                auto waitMs = (DWORD) std::clamp(std::ceil((deadline - accurateTime()) * 1000), 0.0, 1000.0);
                // Other outputs signal _wakeEvent too, which only wakes the loop.
                HANDLE handles[2] = {hostClock, state->_wakeEvent.handle()};
                if (WaitForMultipleObjects(2, handles, FALSE, waitMs) == WAIT_OBJECT_0) {
                    if (hostClockStalled) {
                        mainlog->info("[RunningState::threadProc] Main output events are back");
                        hostClockStalled = false;
                    }
                    shouldPoll = mainOutput->hostClockTick();
                    lastPollTime = accurateTime();
                } else if (double now = accurateTime(); now >= deadline) {
                    if (!hostClockStalled) {
                        mainlog->warn("[RunningState::threadProc] No main output event for {:.1f}ms, "
                                      "calling the host on the timer", (now - lastPollTime) * 1000);
                        hostClockStalled = true;
                        // Without catching up on the time already waited.
                        lastPollTime = now;
                    } else {
                        lastPollTime = std::max(lastPollTime + pollInterval, now - kMaxCatchUpSec);
                    }
                    shouldPoll = true;
                }
            } else {
                // Relative due time in 100ns units; zero would mean an absolute time.
                LARGE_INTEGER due;
                due.QuadPart = -(LONGLONG) ((lastPollTime + pollInterval - accurateTime()) * 1e7);
                if (due.QuadPart >= 0) {
                    // The deadline has passed.
                } else if (pollTimer && SetWaitableTimer(pollTimer.get(), &due, 0, nullptr, nullptr, FALSE)) {
                    HANDLE handles[2] = {state->_wakeEvent.handle(), pollTimer.get()};
                    WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                } else {
                    state->_wakeEvent.wait_for(1);
                }
            }
            lock.lock();
        }

        // Timer event
        if (state->_pollStop) break;
        else if (shouldPoll) {
            ZoneScopedN("[RunningState::threadProc] _shouldPoll");
            pollInputCounter.tick();

            // Returns with `lock` held: false if the stream is stopping.
            auto waitOutputReady = [&] {
                // TODO: ASIO SDK specifies that outputReady 'could' be missing
                // depending on host implementation, but this hasn't been observed
                // till now, for 2+ years. While this issue is purely hypothetical
                // now, might wanna consider if such cases could be a problem, as
                // missing outputReady can cause playback to stall entirely.

                // Invariant: `lock` is held whenever this loop condition is evaluated.
                while (!state->_isOutputReady && !state->_pollStop) {
                    lock.unlock();
                    state->_wakeEvent.wait_for(1);
                    lock.lock();
                }
                return !state->_pollStop;
            };

            // A main output that paces the host takes the block the host fills
            // in this bufferSwitch, as soon as it signals outputReady, which saves
            // a period over taking the one from the previous bufferSwitch.
            bool sameBlock = hostClock != nullptr;
            double hostTime = 0;
            {
                ZoneScopedN("[RunningState::threadProc] _shouldPoll - Polling ASIO data");
                if (!sameBlock) {
                    if (!waitOutputReady()) break;
                    hostTime = state->_host.readBuffer(outputBuffer);
                }
                state->_isOutputReady = false;
                shouldPoll = false;
                lock.unlock();
                state->_host.switchBuffer();
                if (sameBlock) {
                    lock.lock();
                    if (!waitOutputReady()) break;
                    lock.unlock();
                    hostTime = state->_host.readBuffer(outputBuffer);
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

            if (mainOutput) {
                auto ioLatency = currentOutputFrame - mainOutputBaseFrame - mainOutput->playedSampleCount();
                mainlog->trace("[RunningState::threadProc] IO buffer latency: {} frames", ioLatency);
            }
        }

        // Timekeeping for the poll clock
        if (!hostClock) {
            auto currentTime = accurateTime();
            auto targetTime = lastPollTime + pollInterval;
            mainlog->trace("checkPollTimer: current {:.6f} last {:.6f} interval {:.6f}",
                           currentTime, lastPollTime, pollInterval);

            if (currentTime >= targetTime) {
                lastPollTime = std::max(lastPollTime + pollInterval, currentTime - kMaxCatchUpSec);
                mainlog->trace("shouldPoll = true");
                shouldPoll = true;
            }
        }
        Sleep(0);
    }

    if (state->_resetThread.joinable()) {
        state->_resetThread.join();
        state->_graph = std::move(state->_resetGraph);
    }
    timeEndPeriod(tcaps.wPeriodMin);
}
