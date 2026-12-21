// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 2 of the License, or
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

#include "OutputGraph.h"
#include <cmath>
#include <Audioclient.h>
#include "MessageWindow/MessageWindow.h"
#include "audioInputs/AudioSource.h"
#include "audioInputs/keyboardClap/KeyboardClapSource.h"
#include "audioInputs/wasapiOutputLoopback/WASAPIOutputLoopbackSource.h"
#include "audioOutputs/WASAPIOutput/WASAPIOutputEvent.h"
#include "audioOutputs/WdmKs/WdmKsOutput.h"
#include "utils/AppException.h"
#include "utils/SynchronizedClock.h"
#include "utils/logger.h"
#include "utils/utf8convert.h"

namespace {
    // WDM-KS buffer for devices without a durationOverride.
    constexpr double kDefaultWdmKsBufferSec = 0.006;
}

OutputGraph::OutputGraph(const StreamConfig &config, const UserPrefPtr &pref, SynchronizedClock &clock,
                         MessageWindow &msgWindow, std::unique_ptr<OutputGraph> previous)
        : _config(config), _pref(pref), _clock(clock), _msgWindow(msgWindow) {
    if (previous) {
        previous->closeOutputs();
        reopenMainOutput();
    } else {
        // The stream can't start without the main output, but other outputs are skipped
        // when they fail to open. A main output that fails to open through WDM-KS is off
        // instead, with a notification.
        _mainOutput = openOutput(0, config.mainDevice);
        _outputs.push_back(_mainOutput);
    }
    openOtherOutputs(previous ? previous->_loopbackSource.get() : nullptr);

    // The old sources go first: the old loopback source restores the Windows default
    // that the new one records.
    previous = nullptr;
    openSources();
}

OutputGraph::~OutputGraph() {
    closeOutputs();
    _sources.clear();
    _loopbackSource = nullptr;
}

void OutputGraph::closeOutputs() {
    _outputs.clear();
    _mainOutput = nullptr;
}

void OutputGraph::renderSources(int64_t currentFrame, std::vector<std::vector<int32_t>> *buffer) {
    for (auto &source: _sources) {
        source->render(currentFrame, buffer);
    }
}

void OutputGraph::pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    // Outputs that haven't started (or have stopped) can't consume samples.
    for (auto &output: _outputs) {
        if (output && output->started()) output->pushSamples(buffer, hostTime);
    }
}

OutputGraph::MainOutputBackend
OutputGraph::mainOutputBackend(const UserPref &pref, const IMMDevicePtr &device, long bufferSize, int sampleRate) {
    auto deviceId = getDeviceId(device);
    auto friendlyName = getDeviceFriendlyName(device);
    MainOutputBackend result{OutputBackend::WASAPI, 0};
    if (auto backend = findDeviceSetting(pref.outputBackend, deviceId, friendlyName)) {
        result.backend = *backend;
    }
    if (result.backend == OutputBackend::WdmKs) {
        auto duration = findDeviceSetting(pref.durationOverride, deviceId, friendlyName);
        // durationOverride is in 100ns units.
        result.wdmKsBufferFrames = duration
                                    ? (size_t) std::lround((double) *duration * sampleRate / 1e7)
                                    : (size_t) std::lround(kDefaultWdmKsBufferSec * sampleRate);
    } else if (result.backend == OutputBackend::WdmKsDirect) {
        result.wdmKsBufferFrames = 2 * (size_t) bufferSize;
    }
    return result;
}

AudioOutputPtr OutputGraph::openOutput(int index, const IMMDevicePtr &device) {
    if (index == 0) {
        auto main = mainOutputBackend(*_pref, device, _config.bufferSize, _config.sampleRate);
        if (main.backend != OutputBackend::WASAPI) {
            bool direct = main.backend == OutputBackend::WdmKsDirect;
            mainlog->info(L"[OutputGraph] Main output through WDM-KS{}, buffer {} frames",
                          direct ? L" direct" : L"", main.wdmKsBufferFrames);
            try {
                return std::make_shared<WdmKsOutput>(device, _pref, _config.sampleRate, _config.bufferSize,
                                                      main.wdmKsBufferFrames, direct, _clock);
            } catch (AppException &e) {
                // Many devices don't support WDM-KS, and the user chose it, so
                // tell them rather than falling back to WASAPI.
                mainlog->error(L"[OutputGraph] Cannot open the main output through WDM-KS: {}",
                               utf8_to_wstring(e.what()));
                _msgWindow.showTrayNotification(
                        TEXT("trgkASIO: main output is off"),
                        fmt::format(TEXT("{} can't be opened through WDM-KS. Choose another backend "
                                         "for it in the settings. Details are in the log."),
                                    getDeviceFriendlyName(device)));
                return nullptr;
            }
        }
    }

    auto mode = (index == 0) ? WASAPIMode::Exclusive : WASAPIMode::Shared;
    return std::make_shared<WASAPIOutputEvent>(
            device,
            _pref,
            _config.sampleRate,
            _config.bufferSize,
            mode,
            2,
            _clock);
}

void OutputGraph::reopenMainOutput() {
    auto mainDeviceId = getDeviceId(_config.mainDevice);
    auto mainDevices = resolveOutputDevices({mainDeviceId}, L"");
    if (mainDevices.empty()) {
        // Index 0 opens in exclusive mode; don't promote another device to it.
        mainlog->error(L"[OutputGraph] Main output device {} not found. Skipping.", mainDeviceId);
        _outputs.push_back(nullptr);
        return;
    }
    try {
        _mainOutput = openOutput(0, mainDevices[0]);
        _outputs.push_back(_mainOutput);
    } catch (AppException &e) {
        mainlog->error(L"[OutputGraph] {} failed to open: {}. Skipping.", mainDeviceId,
                       utf8_to_wstring(e.what()));
        _outputs.push_back(nullptr);
    }
}

void OutputGraph::openOtherOutputs(const WASAPIOutputLoopbackSource *loopbackSource) {
    // While Redirect audio is on, the Windows default is the loopback device; "(default
    // device)" means the default it replaced.
    std::wstring defaultDeviceId;
    if (auto redirected = loopbackSource ? loopbackSource->redirectedDefaultDeviceId() : std::nullopt) {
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
            mainlog->warn(L"[OutputGraph] {} is already the main output. Skipping.", deviceId);
            continue;
        }
        try {
            _outputs.push_back(openOutput((int) _outputs.size(), device));
        } catch (AppException &e) {
            mainlog->error(L"[OutputGraph] {} failed to open: {}. Skipping.", deviceId,
                           utf8_to_wstring(e.what()));
            _outputs.push_back(nullptr);
        }
    }
}

void OutputGraph::openSources() {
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
