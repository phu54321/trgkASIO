/*  TrgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of TrgkASIO.

    TrgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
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
#include "DriftController.h"
#include "MixLevel.h"
#include "utils/logger.h"
#include "utils/intervalBlock.h"
#include "utils/raiiUtils.h"
#include "utils/utf8convert.h"
#include "utils/EventPerSecondCounter.h"
#include <spdlog/spdlog.h>
#include <algorithm>
#include <numeric>
#include <utility>
#include <cassert>
#include <avrt.h>
#include <timeapi.h>
#include <mmsystem.h>
#include <deque>

#include "audioInputs/keyboardClap/KeyboardClapSource.h"
#include "audioInputs/wasapiOutputLoopback/WASAPIOutputLoopbackSource.h"

#include "audioOutputs/WASAPIOutput/WASAPIOutputEvent.h"
#include "audioOutputs/WaveRT/WaveRTOutput.h"
#include "utils/AppException.h"
#include "utils/accurateTime.h"
#include <tracy/Tracy.hpp>
#include "res/resource.h"

using namespace std::chrono_literals;

extern HINSTANCE g_hInstDLL;

namespace {
    // Drift correction (see DriftController) holds the mean fill of the main output's
    // ring buffer, taken right before each buffer event, at
    //   M + N + (N - gcd(N, M)) / 2 + margin
    // for buffer event size M and ASIO buffer size N. The fill right before an event
    // swings (N - gcd(N, M)) / 2 below its mean from the push/take phase alone, a poll
    // landing just after the event instead of before it takes another N, and the event
    // needs M. The mean is used because a single late poll barely moves it, while it
    // moves the minimum by N.
    constexpr double kDriftTargetMarginSec = 0.001;
    constexpr double kDriftUpdateSec = 1;
    // WaveRT buffer for devices without a durationOverride.
    constexpr double kDefaultWaveRTBufferSec = 0.006;
    // Wakes up to check for stop and reset requests when the host clock stalls.
    constexpr DWORD kHostClockWaitMs = 100;

    /**
     * Loads the settings file, keeping `channelCount` whatever the file says.
     * The host sized its buffers for the channel count the driver started with.
     * @throws AppException if the file can't be parsed.
     */
    UserPrefPtr loadUserPrefWithChannelCount(int channelCount) {
        auto pref = loadUserPref();
        if (pref->channelCount != channelCount) {
            mainlog->warn("[RunningState] Channel count changed to {}. "
                          "Restart the ASIO application to apply it.", pref->channelCount);
            pref->channelCount = channelCount;
        }
        return pref;
    }
}

double RunningState::mainRingFillTarget(long bufferSize, long takeFrames, int sampleRate) {
    long n = bufferSize;
    long m = takeFrames;
    return m + n + (n - std::gcd(n, m)) / 2.0 + kDriftTargetMarginSec * sampleRate;
}

double RunningState::expectedOutputLatency(long bufferSize, long takeFrames, long queuedAtTake, int sampleRate) {
    // At a buffer event, the next frame taken was written (ring fill + time since
    // the last poll) ago and plays after what the endpoint still holds. The time
    // since the last poll averages (N - gcd(N, M)) / 2.
    long n = bufferSize;
    long m = takeFrames;
    return mainRingFillTarget(n, m, sampleRate) + (n - std::gcd(n, m)) / 2.0 + queuedAtTake;
}

RunningState::RunningState(const StreamConfig &config, AsioHost &host)
        : _config(config), _host(host) {
    ZoneScoped;

    _pref = loadUserPrefWithChannelCount(config.channelCount);

    // The stream can't start without the main output, but other outputs are skipped
    // when they fail to open, as on hard reset. A main output that fails to open
    // through WaveRT is off instead, with a notification, as on hard reset.
    _mainOutput = openOutput(0, config.mainDevice);
    _outputList.push_back(_mainOutput);
    openOtherOutputs();
    openSources();
    updateTrayTooltip(std::nullopt);

    _msgWindow.setResetHandler([this] { requestHardReset(); });
    _msgWindow.setResetHotkey(_pref->resetHotkey, [this] { requestHardReset(); });

    _pollThread = std::thread(RunningState::threadProc, this);
}

RunningState::~RunningState() {
    ZoneScoped;
    _msgWindow.setResetHandler(nullptr);
    _msgWindow.setResetHotkey(Hotkey{}, nullptr);
    signalStop();
    _pollThread.join();

    // (*) Since we're passing a reference to _clockNotifier to all output devices
    // they must be cleared explicitly on the destructor before _clockNotifier is destructed.

    // Clear output devices
    _outputList.clear();
    _mainOutput = nullptr;

    // Clear input devices
    _sources.clear();
    _loopbackSource = nullptr;
}


RunningState::MainOutputBackend
RunningState::mainOutputBackend(const UserPref &pref, const IMMDevicePtr &device, long bufferSize, int sampleRate) {
    auto deviceId = getDeviceId(device);
    auto friendlyName = getDeviceFriendlyName(device);
    MainOutputBackend result{OutputBackend::WASAPI, 0};
    if (auto backend = findDeviceSetting(pref.outputBackend, deviceId, friendlyName)) {
        result.backend = *backend;
    }
    if (result.backend == OutputBackend::WaveRT) {
        auto duration = findDeviceSetting(pref.durationOverride, deviceId, friendlyName);
        // durationOverride is in 100ns units.
        result.waveRTBufferFrames = duration
                                    ? (size_t) std::lround((double) *duration * sampleRate / 1e7)
                                    : (size_t) std::lround(kDefaultWaveRTBufferSec * sampleRate);
    } else if (result.backend == OutputBackend::WaveRTDirect) {
        result.waveRTBufferFrames = 2 * (size_t) bufferSize;
    }
    return result;
}

AudioOutputPtr RunningState::openOutput(int index, const IMMDevicePtr &device) {
    if (index == 0) {
        auto main = mainOutputBackend(*_pref, device, _config.bufferSize, _config.sampleRate);
        if (main.backend != OutputBackend::WASAPI) {
            bool direct = main.backend == OutputBackend::WaveRTDirect;
            mainlog->info(L"[RunningState] Main output through WaveRT{}, buffer {} frames",
                          direct ? L" direct" : L"", main.waveRTBufferFrames);
            try {
                // (*) below
                return std::make_shared<WaveRTOutput>(device, _pref, _config.sampleRate, _config.bufferSize,
                                                      main.waveRTBufferFrames, direct, _clock);
            } catch (AppException &e) {
                // Many devices don't support WaveRT, and the user chose it, so
                // tell them rather than falling back to WASAPI.
                mainlog->error(L"[RunningState] Cannot open the main output through WaveRT: {}",
                               utf8_to_wstring(e.what()));
                _msgWindow.showTrayNotification(
                        TEXT("trgkASIO: main output is off"),
                        fmt::format(TEXT("{} can't be opened through WaveRT. Choose another backend "
                                         "for it in the settings. Details are in the log."),
                                    getDeviceFriendlyName(device)));
                return nullptr;
            }
        }
    }

    auto mode = (index == 0) ? WASAPIMode::Exclusive : WASAPIMode::Shared;
    // (*) Since we're passing a reference to _clock to all outputs,
    // they must be cleared explicitly on the destructor before _clock is destructed.
    auto output = std::make_shared<WASAPIOutputEvent>(
            device,
            _pref,
            _config.sampleRate,
            _config.bufferSize,
            mode,
            2,
            _clock);  // (*)
    return output;
}

void RunningState::updateTrayTooltip(std::optional<double> latencyFrames) {
    double msPerFrame = 1000.0 / _config.sampleRate;
    auto tooltip = fmt::format(TEXT("Sample rate {}Hz"), _config.sampleRate);
    if (_mainOutput) {
        auto outputBufferSize = _mainOutput->deviceBufferFrames();
        tooltip += fmt::format(TEXT("\nASIO buffer {} ({:.2f}ms), {} buffer {} ({:.2f}ms)"),
                               _config.bufferSize, _config.bufferSize * msPerFrame,
                               _mainOutput->backendName(), outputBufferSize, outputBufferSize * msPerFrame);
        if (latencyFrames) {
            tooltip += fmt::format(TEXT("\nOutput latency {:.0f} samples ({:.2f}ms)"),
                                   *latencyFrames, *latencyFrames * msPerFrame);
        }
    } else {
        tooltip += TEXT("\nMain output not open");
    }
    _msgWindow.setTrayTooltip(tooltip);
}

void RunningState::openOtherOutputs() {
    // While Redirect audio is on, the Windows default is the loopback device; "(default
    // device)" means the default it replaced.
    std::wstring defaultDeviceId;
    if (auto redirected = _loopbackSource ? _loopbackSource->redirectedDefaultDeviceId() : std::nullopt) {
        defaultDeviceId = *redirected;
    } else if (auto defaultDevice = getDefaultOutputDevice()) {
        defaultDeviceId = getDeviceId(defaultDevice);
    }

    std::vector<std::wstring> targets;
    if (_pref->deviceIdList.size() > 1) {
        targets.assign(_pref->deviceIdList.begin() + 1, _pref->deviceIdList.end());
    }
    auto mainDeviceId = getDeviceId(_config.mainDevice);
    for (auto &device: resolveOutputDevices(targets, defaultDeviceId)) {
        auto deviceId = getDeviceId(device);
        if (deviceId == mainDeviceId) {
            mainlog->warn(L"[RunningState] {} is already the main output. Skipping.", deviceId);
            continue;
        }
        try {
            _outputList.push_back(openOutput((int) _outputList.size(), device));
        } catch (AppException &e) {
            mainlog->error(L"[RunningState] {} failed to open: {}. Skipping.", deviceId,
                           utf8_to_wstring(e.what()));
            _outputList.push_back(nullptr);
        }
    }
}

void RunningState::openSources() {
    if (_pref->clapGain > 0) {
        _sources.push_back(std::make_shared<KeyboardClapSource>(_config.sampleRate, _pref->clapGain));
    }

    // Note: `loopbackInputDevice` might be the same device with `mainOutput`.
    // In this case, it's advisable to just ignore `loopbackInputDevice` rather than
    // not outputing anything to `mainOutput`. For that, `mainOutput` variable should
    // be initialized in prior to `WASAPIOutputLoopbackSource` initialization.
    if (!_pref->loopbackInputDevice.empty()) {
        auto pDevices = getIMMDeviceList();
        for (auto &pDevice: pDevices) {
            auto pDeviceId = getDeviceId(pDevice);
            auto pDeviceFriendlyName = getDeviceFriendlyName(pDevice);
            if (pDeviceId == _pref->loopbackInputDevice ||
                pDeviceFriendlyName == _pref->loopbackInputDevice) {
                try {
                    mainlog->info(L"Initialzing WASAPIOutputLoopbackSource with {}", pDeviceId);
                    _loopbackSource = std::make_shared<WASAPIOutputLoopbackSource>(
                            pDevice, _pref->channelCount, _config.sampleRate,
                            _pref->autoChangeOutputToLoopback);
                    _sources.push_back(_loopbackSource);
                } catch (AppException &e) {
                    mainlog->error(L"{} Exception while initializing WASAPIOutputLoopbackSource with: {}", pDeviceId,
                                   utf8_to_wstring(e.what()));
                }
                break;
            }
        }
    }
}

void RunningState::requestHardReset() {
    _hardResetRequested = true;
    _clock.tick();
}

void RunningState::hardReset() {
    ZoneScoped;
    mainlog->info("[RunningState::hardReset] Reopening outputs");
    for (size_t i = 0; i < _outputList.size(); i++) {
        if (_outputList[i]) {
            mainlog->info("  - output #{} started: {}", i, _outputList[i]->started());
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

    // Close every output first, so that exclusive mode devices are released before reopening.
    _mainOutput = nullptr;
    _outputList.clear();

    // The main output keeps the device it started with, looked up again by ID.
    auto mainDeviceId = getDeviceId(_config.mainDevice);
    auto mainDevices = resolveOutputDevices({mainDeviceId}, L"");
    if (mainDevices.empty()) {
        // Index 0 opens in exclusive mode; don't promote another device to it.
        mainlog->error(L"[RunningState::hardReset] Main output device {} not found. Skipping.", mainDeviceId);
        _outputList.push_back(nullptr);
    } else {
        try {
            _mainOutput = openOutput(0, mainDevices[0]);
            _outputList.push_back(_mainOutput);
        } catch (AppException &e) {
            mainlog->error(L"[RunningState::hardReset] {} failed to open: {}. Skipping.", mainDeviceId,
                           utf8_to_wstring(e.what()));
            _outputList.push_back(nullptr);
        }
    }

    openOtherOutputs();

    // After the outputs, which resolve "(default device)" through the old loopback source.
    // The old one goes first: it restores the Windows default that the new one records.
    _sources.clear();
    _loopbackSource = nullptr;
    openSources();
    updateTrayTooltip(std::nullopt);

    mainlog->info("[RunningState::hardReset] Done in {:.1f}ms, {} of {} output(s) open",
                  (accurateTime() - startTime) * 1000,
                  std::count_if(_outputList.begin(), _outputList.end(), [](auto &o) { return o != nullptr; }),
                  _outputList.size());
}

void RunningState::signalOutputReady() {
    ZoneScoped;
    {
        std::unique_lock lock(_clockStateLock);
        _isOutputReady = true;
    }
    _clock.tick();
}

void RunningState::signalStop() {
    ZoneScoped;
    {
        std::unique_lock lock(_clockStateLock);
        _pollStop = true;
    }
    _clock.tick();
}

void RunningState::threadProc(RunningState *state) {
    // hardReset looks up and opens devices on this thread.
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
    const double nominalPollInterval = (double) state->_config.bufferSize / state->_config.sampleRate;
    double pollInterval = nominalPollInterval;
    bool shouldPoll = true;

    IntervalBlock driftUpdateBlock(kDriftUpdateSec);
    DriftController drift;
    OutputRing::BufferedBeforeLoad driftBuffered{};
    double driftTarget = 0;
    double latencyMaxSinceLog = 0;
    std::optional<double> deviceRatePpm;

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

    while (true) {
        if (state->_hardResetRequested.exchange(false)) {
            state->hardReset();
            mainOutputBaseFrame = currentOutputFrame;
            // Don't catch up on the periods missed while reopening.
            lastPollTime = accurateTime();
        }

        // With a main output that drives the host's callbacks, the poll clock and
        // the drift control are not used.
        HANDLE hostClock = state->_mainOutput ? state->_mainOutput->hostClockEvent() : nullptr;

        if (driftUpdateBlock.due() && state->_mainOutput) {
            if (auto buffered = state->_mainOutput->takeBufferedBeforeLoad()) {
                driftBuffered = *buffered;
                latencyMaxSinceLog = std::max(latencyMaxSinceLog, buffered->latencyMax.value_or(0));
                if (!hostClock) {
                    driftTarget = mainRingFillTarget(bufferSize,
                                                     (long) state->_mainOutput->takeFrames(),
                                                     state->_config.sampleRate);
                    deviceRatePpm = state->_mainOutput->deviceRatePpm();
                    double driftPpm = drift.update(driftBuffered.mean, driftTarget, deviceRatePpm);
                    // Too much buffered: poll a little slower.
                    pollInterval = nominalPollInterval * (1 + driftPpm * 1e-6);
                }
                if (driftBuffered.latencyMean) state->updateTrayTooltip(driftBuffered.latencyMean);
            }
        }

        if (intervalLogBlock.due() && state->_mainOutput) {
            double msPerFrame = 1000.0 / state->_config.sampleRate;
            if (driftBuffered.latencyMean) {
                mainlog->info("[RunningState::threadProc] Main output latency from the host's buffer, "
                              "excluding hardware: "
                              "mean {:.2f}ms ({:.0f} frames), max {:.2f}ms since the last report",
                              *driftBuffered.latencyMean * msPerFrame, *driftBuffered.latencyMean,
                              latencyMaxSinceLog * msPerFrame);
            }
            latencyMaxSinceLog = 0;
            if (!hostClock) {
                mainlog->info("[RunningState::threadProc] Main output ring buffer at buffer events: "
                              "mean {:.0f} frames (target {:.0f}), min {}, poll interval {:+.1f}ppm, "
                              "device clock {}",
                              driftBuffered.mean, driftTarget, driftBuffered.min, drift.ppm(),
                              deviceRatePpm ? fmt::format("{:+.1f}ppm", *deviceRatePpm) : "not measured");
            }
        }
        mainLoopCounter.tick();

        std::unique_lock lock(state->_clockStateLock);
        if (!shouldPoll && !state->_pollStop) {
            lock.unlock();
            if (hostClock) {
                // Other outputs tick _clock too, which only wakes the loop.
                HANDLE handles[2] = {hostClock, state->_clock.event()};
                if (WaitForMultipleObjects(2, handles, FALSE, kHostClockWaitMs) == WAIT_OBJECT_0) {
                    shouldPoll = state->_mainOutput->hostClockTick();
                }
                // If the output stops, the poll clock takes over from now
                // instead of catching up on every period since it started.
                lastPollTime = accurateTime();
            } else {
                // Relative due time in 100ns units; zero would mean an absolute time.
                LARGE_INTEGER due;
                due.QuadPart = -(LONGLONG) ((lastPollTime + pollInterval - accurateTime()) * 1e7);
                if (due.QuadPart >= 0) {
                    // The deadline has passed.
                } else if (pollTimer && SetWaitableTimer(pollTimer.get(), &due, 0, nullptr, nullptr, FALSE)) {
                    HANDLE handles[2] = {state->_clock.event(), pollTimer.get()};
                    WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                } else {
                    state->_clock.wait_for(1);
                }
            }
            lock.lock();
        }

        // Timer event
        if (state->_pollStop) break;
        else if (shouldPoll) {
            ZoneScopedN("[RunningState::threadProc] _shouldPoll");
            pollInputCounter.tick();

            // Wait for output
            if (!state->_isOutputReady) {
                mainlog->trace("[RunningState::threadProc] unlock _mutex d/t notifier wait");
                // Invariant: `lock` is held whenever this loop condition is evaluated.
                while (!state->_isOutputReady && !state->_pollStop) {
                    lock.unlock();
                    state->_clock.wait_for(1);
                    lock.lock();
                }
                mainlog->trace("[RunningState::threadProc] re-lock _mutex after notifier wait");
            }
            if (state->_pollStop) break;
            state->_isOutputReady = false;
            shouldPoll = false;
            mainlog->trace("[RunningState::threadProc] unlock _mutex after flag set");
            lock.unlock();

            // Put asio main input.
            double hostTime;
            {
                ZoneScopedN("[RunningState::threadProc] _shouldPoll - Polling ASIO data");
                hostTime = state->_host.pull(outputBuffer);
                hostToMixLevel(outputBuffer);
            }

            // Add additional sources
            for (auto &source: state->_sources) {
                source->render(currentOutputFrame, &outputBuffer);
            }

            // TODO: add additional processing

            mixToOutputLevel(outputBuffer);

            // Output
            {
                ZoneScopedN("[RunningState::threadProc] _shouldPoll - Pushing outputs");
                // Outputs that haven't started (or have stopped) can't consume samples.
                for (auto &output: state->_outputList) {
                    if (output && output->started()) output->pushSamples(outputBuffer, hostTime);
                }
            }
            currentOutputFrame += bufferSize;

            if (state->_mainOutput) {
                auto ioLatency = currentOutputFrame - mainOutputBaseFrame - state->_mainOutput->playedSampleCount();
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
                lastPollTime += pollInterval;
                mainlog->trace("shouldPoll = true");
                shouldPoll = true;
            }
        }
        Sleep(0);
    }

    timeEndPeriod(tcaps.wPeriodMin);
}
