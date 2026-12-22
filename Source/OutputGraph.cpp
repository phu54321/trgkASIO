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

#include "OutputGraph.h"
#include <Audioclient.h>
#include "MessageWindow/MessageWindow.h"
#include "audioInputs/AudioSource.h"
#include "audioInputs/wasapiOutputLoopback/OutputRedirect.h"
#include "audioInputs/wasapiOutputLoopback/WASAPIOutputLoopbackSource.h"
#include "audioOutputs/WASAPIOutput/WASAPIOutputEvent.h"
#include "audioOutputs/Direct/DirectOutput.h"
#include "audioOutputs/WASAPIOutput/WasapiExclusiveStream.h"
#include "audioOutputs/WdmKs/WdmKsStream.h"
#include "utils/AppException.h"
#include "utils/SynchronizedClock.h"
#include "pref/DeviceList.h"
#include "utils/logger.h"
#include "utils/utf8convert.h"
#include "utils/w32StringGetter.h"
#include "res/resource.h"
#include <spdlog/fmt/xchar.h>

extern HINSTANCE g_hInstDLL;

OutputGraph::OutputGraph(const StreamConfig &config, const UserPrefSnapshot &pref, SynchronizedClock &clock,
                         MessageWindow &msgWindow, std::unique_ptr<OutputGraph> previous)
        : _config(config), _pref(pref), _clock(clock), _msgWindow(msgWindow) {
    if (previous) {
        previous->closeOutputs();
        reopenMainOutput();
    } else {
        _mainOutput = openMainOutput(config.mainDevice);
        _outputs.push_back(_mainOutput);
    }
    openOtherOutputs();

    // Release the old capture client before opening the new one.
    previous = nullptr;
    openSources();
}

OutputGraph::~OutputGraph() {
    closeOutputs();
}

void OutputGraph::closeOutputs() {
    _redirect.reset();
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
    // Opening a device doesn't guarantee it will start. Only wake the
    // redirect worker when pushing to a started main output.
    if (_redirect && _mainOutput && _mainOutput->started()) {
        _redirect->onMainOutputStarted();
    }
}

AudioOutputPtr OutputGraph::openMainOutput(const IMMDevicePtr &device) {
    enum class Transport { WaveRT, WasapiExclusive, KsStreaming };
    auto transportName = [](Transport transport) {
        switch (transport) {
            case Transport::WaveRT:
                return L"WaveRT";
            case Transport::WasapiExclusive:
                return L"WASAPI exclusive";
            default:
                return L"KS streaming";
        }
    };
    auto open = [&](Transport transport) -> AudioOutputPtr {
        auto sampleRate = _config.sampleRate;
        auto halfFrames = (size_t) _config.bufferSize;
        auto stream = transport == Transport::WasapiExclusive
                      ? WasapiExclusiveStream::open(device, _pref, sampleRate, halfFrames)
                      : openWdmKsStream(device, _pref, sampleRate, halfFrames,
                                        transport == Transport::WaveRT ? KsTransport::WaveRT
                                                                       : KsTransport::Standard);
        return std::make_shared<DirectOutput>(getDeviceId(device), std::move(stream),
                                              _pref->channelCount, _config.sampleRate);
    };

    // Fastest first. WASAPI exclusive goes through the same WaveRT buffer where
    // there is one, and through the driver's own queue otherwise, which KS
    // streaming may queue further.
    std::vector<Transport> transports;
    auto setting = findDeviceSetting(_pref->outputBackendOverride, getDeviceId(device), getDeviceFriendlyName(device));
    if (!setting) transports = {Transport::WaveRT, Transport::WasapiExclusive, Transport::KsStreaming};
    else if (*setting == OutputBackend::WdmKs) transports = {Transport::WaveRT, Transport::KsStreaming};
    else transports = {Transport::WasapiExclusive};

    std::wstring tried, reasons;
    for (auto transport: transports) {
        mainlog->debug(L"[OutputGraph] Main output through {}", transportName(transport));
        try {
            return open(transport);
        } catch (AppException &e) {
            auto reason = utf8_to_wstring(e.what());
            mainlog->debug(L"[OutputGraph] Cannot open the main output through {}: {}", transportName(transport),
                          reason);
            if (!tried.empty()) tried += L", ";
            tried += transportName(transport);
            reasons += fmt::format(L"\n{}: {}", transportName(transport), reason);
        }
    }

    // There's no fallback that keeps the latency, so tell the user. The notification
    // is cut at 255 characters, so the first transport's reason comes first.
    mainlog->error(L"[OutputGraph] Main output is off: tried {}", tried);
    _msgWindow.showTrayNotification(
            getResourceString(g_hInstDLL, IDS_NOTIFY_OFF_TITLE),
            fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_CANNOT_OPEN)),
                        getDeviceFriendlyName(device), reasons));
    return nullptr;
}

AudioOutputPtr OutputGraph::openSharedOutput(const IMMDevicePtr &device, bool muted) {
    return std::make_shared<WASAPIOutputEvent>(
            device,
            _pref,
            _config.sampleRate,
            _config.bufferSize,
            2,
            muted,
            _clock);
}

void OutputGraph::reopenMainOutput() {
    auto mainDeviceId = getDeviceId(_config.mainDevice);
    auto mainDevices = resolveOutputDevices({mainDeviceId}, L"");
    if (mainDevices.empty()) {
        // Index 0 opens in exclusive mode; don't promote another device to it.
        mainlog->error(L"[OutputGraph] Main output device {} not found. Skipping.", mainDeviceId);
        _msgWindow.showTrayNotification(
                getResourceString(g_hInstDLL, IDS_NOTIFY_OFF_TITLE),
                fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_NOT_CONNECTED)),
                            getDeviceFriendlyName(_config.mainDevice)));
        _outputs.push_back(nullptr);
        return;
    }
    _mainOutput = openMainOutput(mainDevices[0]);
    _outputs.push_back(_mainOutput);
}

void OutputGraph::openOtherOutputs() {
    auto defaultDeviceId = getDeviceId(getDefaultOutputDevice());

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
        auto deviceName = getDeviceFriendlyName(device);
        if (_pref->loopback.inputDevice == deviceId || _pref->loopback.inputDevice == deviceName) {
            // The loopback source would mix this output's sound back in, louder each time.
            mainlog->warn(L"[OutputGraph] {} is also the loopback input. Skipping.", deviceId);
            _msgWindow.showTrayNotification(
                    getResourceString(g_hInstDLL, IDS_NOTIFY_FEEDBACK_TITLE),
                    fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_FEEDBACK)), deviceName));
            continue;
        }
        try {
            auto &mutedOutputs = _pref->mutedOutputs;
            bool muted = mutedOutputs.count(deviceId) || mutedOutputs.count(deviceName) ||
                         (deviceId == defaultDeviceId && mutedOutputs.count(kDefaultDevice));
            _outputs.push_back(openSharedOutput(device, muted));
        } catch (AppException &e) {
            mainlog->error(L"[OutputGraph] {} failed to open: {}. Skipping.", deviceId,
                           utf8_to_wstring(e.what()));
            _outputs.push_back(nullptr);
        }
    }
}

void OutputGraph::openSources() {
    if (!_pref->loopback.inputDevice.empty()) {
        auto pDevices = getIMMDeviceList();
        for (auto &pDevice: pDevices) {
            auto pDeviceId = getDeviceId(pDevice);
            auto pDeviceFriendlyName = getDeviceFriendlyName(pDevice);
            if (pDeviceId == _pref->loopback.inputDevice ||
                pDeviceFriendlyName == _pref->loopback.inputDevice) {
                if (pDeviceId == getDeviceId(_config.mainDevice)) {
                    // The main output takes the device from other programs, and redirecting
                    // would mute it.
                    mainlog->warn(L"[OutputGraph] {} is also the main output. Leaving the loopback input off.",
                                  pDeviceId);
                    _msgWindow.showTrayNotification(
                            getResourceString(g_hInstDLL, IDS_NOTIFY_LOOPBACK_OFF_TITLE),
                            fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_LOOPBACK_OFF)),
                                        pDeviceFriendlyName));
                    break;
                }
                try {
                    mainlog->info(L"Initializing WASAPIOutputLoopbackSource with {}", pDeviceId);
                    // Without the main output, redirecting would silence every other program.
                    bool redirect = _pref->loopback.redirectDefaultOutput && _mainOutput;
                    if (redirect != _pref->loopback.redirectDefaultOutput) {
                        mainlog->warn("[OutputGraph] Main output is off. Leaving the Windows default output as is.");
                    }
                    auto notifyFailure = [&window = _msgWindow, name = pDeviceFriendlyName] {
                        window.showTrayNotification(
                                getResourceString(g_hInstDLL, IDS_NOTIFY_LOOPBACK_OFF_TITLE),
                                fmt::format(fmt::runtime(getResourceString(g_hInstDLL, IDS_NOTIFY_LOOPBACK_STOPPED)),
                                            name));
                    };
                    auto source = std::make_shared<WASAPIOutputLoopbackSource>(
                            pDevice, _pref->channelCount, _config.sampleRate,
                            _config.bufferSize, _pref->loopback.volume / 100.0, std::move(notifyFailure));
                    _sources.push_back(source);
                    if (redirect && source->canRenderBlock()) {
                        _redirect = std::make_unique<OutputRedirect>(
                                pDevice, _config.mainDevice, [source] { return source->failed(); });
                    }
                } catch (AppException &e) {
                    mainlog->error(L"{} Exception while initializing WASAPIOutputLoopbackSource with: {}", pDeviceId,
                                   utf8_to_wstring(e.what()));
                }
                break;
            }
        }
    }
}
