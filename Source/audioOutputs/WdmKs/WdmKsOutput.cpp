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

#include "WdmKsOutput.h"
#include "KsFilter.h"
#include "KsStreamingStream.h"
#include "WaveRTStream.h"
#include <Audioclient.h>
#include <avrt.h>
#include <cmath>
#include <cstring>

#include "../WASAPIOutput/createOutputIAudioClient.h"
#include "../../utils/AppException.h"
#include "../../utils/WASAPIUtils.h"
#include "../../utils/accurateTime.h"
#include "../../utils/logger.h"
#include "../../utils/raiiUtils.h"
#include "../../utils/utf8convert.h"
#include "tracy/Tracy.hpp"

namespace {
    constexpr double kClockSettleSec = 2;
    // The events' timing jitters by up to a millisecond or so, which is an
    // error of about 17ppm over a minute.
    constexpr double kClockMinSpanSec = 60;
    constexpr DWORD kStallTimeoutMs = 500;
    // Buffer for devices without a durationOverride.
    constexpr double kDefaultBufferSec = 0.006;

    // Opening the device in WASAPI exclusive mode makes the audio engine close
    // its pin, which stays free once the client is released.
    bool preemptAudioEngine(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefPtr &pref,
                            int sampleRate, WAVEFORMATEXTENSIBLE *format) {
        std::shared_ptr<IAudioClient> client;
        return FindOutputStreamFormat(pDevice, pref, sampleRate, WASAPIMode::Exclusive, format, &client);
    }
}

WdmKsOutput::WdmKsOutput(const std::shared_ptr<IMMDevice> &pDevice,
                         const UserPrefPtr &pref,
                         int sampleRate,
                         UINT32 inputBufferSize,
                         bool direct,
                         SynchronizedClock &clock)
        : AudioOutput(pref->channelCount, sampleRate), _direct(direct), _pref(pref),
          _requestedBufferFrames(requestedBufferFrames(*pref, pDevice, inputBufferSize, sampleRate, direct)),
          _pDevice(pDevice),
          _inputBufferSize(inputBufferSize), _clock(clock) {
    ZoneScoped;
    _deviceId = getDeviceId(pDevice);

    // Gives the format WASAPI exclusive mode would use, which the driver supports.
    if (!preemptAudioEngine(pDevice, pref, sampleRate, &_waveFormat)) {
        throw AppException("WDM-KS: no exclusive stream format");
    }
    openStream();

    _ring = std::make_unique<OutputRing>(_channelNum, sampleRate, _inputBufferSize,
                                         (_inputBufferSize + 2 * _halfFrames) * 2);

    if (_direct) {
        startStream();
    } else {
        _stopEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        _playThread = std::thread(&WdmKsOutput::playThread, this);
    }
}

size_t WdmKsOutput::requestedBufferFrames(const UserPref &pref, const std::shared_ptr<IMMDevice> &pDevice,
                                          UINT32 inputBufferSize, int sampleRate, bool direct) {
    if (direct) return 2 * (size_t) inputBufferSize;
    // durationOverride is in 100ns units.
    auto duration = findDeviceSetting(pref.durationOverride, getDeviceId(pDevice), getDeviceFriendlyName(pDevice));
    double seconds = duration ? *duration / 1e7 : kDefaultBufferSec;
    return (size_t) std::lround(seconds * sampleRate);
}

WdmKsOutput::~WdmKsOutput() {
    ZoneScoped;
    if (_playThread.joinable()) {
        SetEvent(_stopEvent);
        _playThread.join();
    }
    if (_stopEvent) CloseHandle(_stopEvent);
    if (_stream) _stream->close();
}

void WdmKsOutput::openStream() {
    std::vector<std::wstring> filters;
    auto pins = findRenderPins(_pDevice.get(), &filters);
    for (auto &filter: filters) mainlog->debug(L"{} WDM-KS: filter {}", _deviceId, filter);
    if (pins.empty()) {
        mainlog->error(L"{} WDM-KS: no streaming render pin", _deviceId);
        throw AppException("WDM-KS: no render pin");
    }

    size_t halfFrames = _direct ? _inputBufferSize : (_requestedBufferFrames + 1) / 2;

    // WaveRT where the driver supports it, as the device reads the buffer in
    // place; standard streaming otherwise. Pins come in filter order, which puts
    // the host pin before offload pins, so a busy pin is preempted rather than
    // skipped.
    for (bool looped: {true, false}) for (auto &pin: pins) {
        if (looped ? !pin.loopedStreaming : !pin.standardStreaming) continue;
        std::unique_ptr<KsHalfStream> stream;
        if (looped) stream = std::make_unique<WaveRTStream>();
        else stream = std::make_unique<KsStreamingStream>();
        DWORD error = stream->open(pin.filterPath, pin.pinId, _waveFormat, halfFrames);
        if (error != ERROR_SUCCESS) {
            mainlog->info(L"{} WDM-KS: pin {} busy ({}), preempting the audio engine", _deviceId, pin.pinId, error);
            WAVEFORMATEXTENSIBLE format;
            preemptAudioEngine(_pDevice, _pref, _sampleRate, &format);
            error = stream->open(pin.filterPath, pin.pinId, _waveFormat, halfFrames);
        }
        if (error != ERROR_SUCCESS) {
            mainlog->warn(L"{} WDM-KS: cannot open pin {} through {}: {} failed ({})", _deviceId, pin.pinId,
                          stream->name(), utf8_to_wstring(stream->failedStep()), error);
            continue;
        }

        mainlog->info(L"{} WDM-KS: opened pin {} \"{}\" on {} through {}, halves of {} frames (requested {})",
                      _deviceId, pin.pinId, pin.name, pin.filterPath, stream->name(),
                      stream->halfFrames(), halfFrames);
        // In direct mode each half must be one ASIO buffer.
        if (_direct && stream->halfFrames() != _inputBufferSize) {
            stream->close();
            throw AppException("WDM-KS direct: the driver changed the buffer size");
        }
        _halfFrames = stream->halfFrames();
        _backendName = std::wstring(stream->name()) + (_direct ? L" direct" : L"");
        _stream = std::move(stream);
        return;
    }
    throw AppException("WDM-KS: cannot open a render pin");
}

void WdmKsOutput::startStream() {
    const size_t halfBytes = _halfFrames * _waveFormat.Format.nBlockAlign;
    memset(_stream->half(0), 0, halfBytes);
    memset(_stream->half(1), 0, halfBytes);
    _next = 0;
    _halvesPlayed = 0;
    {
        // The count of halves played starts over.
        std::lock_guard guard(_clockMutex);
        _clockFirst.reset();
        _clockAnchor.reset();
    }
    if (DWORD error = _stream->start()) {
        mainlog->error(L"{} WDM-KS: {} failed ({})", _deviceId, utf8_to_wstring(_stream->failedStep()), error);
        throw AppException("WDM-KS: cannot start the pin");
    }
    _lastPlayedTime = accurateTime();
    _started = true;
}

void WdmKsOutput::restartStream() {
    ZoneScoped;
    _started = false;
    _stream->close();
    _stream.reset();
    try {
        openStream();
        startStream();
        mainlog->info(L"{} WDM-KS: restarted the pin", _deviceId);
    } catch (AppException &e) {
        if (_stream) _stream->close();
        mainlog->error(L"{} WDM-KS: cannot restart the pin ({}). Stopping this output.",
                       _deviceId, utf8_to_wstring(e.what()));
    }
}

void WdmKsOutput::recover() {
    if (!_direct) {
        restartStream();
        return;
    }
    // Reopening the pin here would hold up the host's callbacks.
    mainlog->warn(L"{} WDM-KS direct: stopping, asking for the outputs to be reopened", _deviceId);
    _started = false;
    _reopenRequested = true;
}

bool WdmKsOutput::onPlayed() {
    double now = accurateTime();
    double interval = now - _lastPlayedTime;
    _lastPlayedTime = now;

    // Events come every half buffer, so a whole buffer without one means one
    // was missed. When both halves share an event, the halves are then out of
    // step, and only a fresh start brings them back.
    if (_stream->sharesOneEvent() && interval * _sampleRate > (double) (2 * _halfFrames)) {
        mainlog->warn(L"{} WDM-KS: {:.2f}ms since the previous event (buffer {:.2f}ms)",
                      _deviceId, interval * 1000, 1000.0 * 2 * _halfFrames / _sampleRate);
        recover();
        return false;
    }

    _halvesPlayed++;
    ClockSample sample{now, (double) (_halvesPlayed * _halfFrames)};
    std::lock_guard guard(_clockMutex);
    if (!_clockFirst) _clockFirst = sample;
    if (!_clockAnchor && sample.time - _clockFirst->time >= kClockSettleSec) _clockAnchor = sample;
    _clockLatest = sample;
    return true;
}

void WdmKsOutput::fillHalf() {
    ZoneScoped;
    // The other half is still to play.
    OutputRing::Destination destination{_stream->half(_next), _halfFrames};
    bool taken = _ring->take(&destination, 1, _waveFormat.Format.wBitsPerSample / 8,
                             (double) _halfFrames, _lastPlayedTime);
    if (taken) {
        _playedSampleCount += (int64_t) _halfFrames;
    } else {
        memset(destination.data, 0, _halfFrames * _waveFormat.Format.nBlockAlign);
    }
    DWORD error = _stream->submit(_next);
    _next ^= 1;

    if (!taken) {
        mainlog->warn(L"{} [----------] Skipped pushing to WDM-KS", _deviceId);
    }
    if (error != ERROR_SUCCESS) {
        mainlog->error(L"{} WDM-KS: {} failed ({})", _deviceId,
                       utf8_to_wstring(_stream->failedStep()), error);
        recover();
    }
}

void WdmKsOutput::pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    ZoneScoped;
    if (!_started) return;
    if (buffer.size() != (size_t) _channelNum || buffer[0].size() != _inputBufferSize) {
        mainlog->error(L"{} WDM-KS: invalid buffer {}x{}, expected {}x{}", _deviceId,
                       buffer.size(), buffer.empty() ? 0 : buffer[0].size(), _channelNum, _inputBufferSize);
        return;
    }
    if (_direct) {
        // Without an event, as when the poll timer stands in for missing
        // events, both halves are still the device's.
        if (!_halfPlayed) return;
        _halfPlayed = false;
    }
    if (!_ring->push(buffer, hostTime)) {
        mainlog->warn(L"{} [++++++++++] Write overflow!", _deviceId);
        return;
    }
    // The block just pushed is exactly the half that just played.
    if (_direct) fillHalf();
}

bool WdmKsOutput::hostClockTick() {
    _halfPlayed = _started && onPlayed();
    return _halfPlayed;
}

std::optional<double> WdmKsOutput::deviceRatePpm() {
    std::lock_guard guard(_clockMutex);
    if (!_clockAnchor) return std::nullopt;
    double elapsed = _clockLatest.time - _clockAnchor->time;
    if (elapsed < kClockMinSpanSec) return std::nullopt;
    double rate = (_clockLatest.frames - _clockAnchor->frames) / elapsed;
    return (rate / _sampleRate - 1) * 1e6;
}

void WdmKsOutput::playThread() {
    ComInitializer comInitializer;

    DWORD taskIndex = 0;
    if (AvSetMmThreadCharacteristics(TEXT("Pro Audio"), &taskIndex)) {
        mainlog->info(L"{} WDM-KS play thread joined MMCSS Pro Audio (task index {})", _deviceId, taskIndex);
    } else {
        mainlog->error(L"{} AvSetMmThreadCharacteristics failed ({})", _deviceId, GetLastError());
    }

    try {
        startStream();
    } catch (AppException &e) {
        mainlog->error(L"{} WDM-KS: {}. Stopping this output.", _deviceId, utf8_to_wstring(e.what()));
        return;
    }

    while (_started) {
        // A restart replaces the events.
        HANDLE events[2] = {_stopEvent, _stream->playedEvent(_next)};
        DWORD waitResult = WaitForMultipleObjects(2, events, FALSE, kStallTimeoutMs);
        if (waitResult == WAIT_OBJECT_0) break;
        if (waitResult == WAIT_TIMEOUT) {
            mainlog->warn(L"{} WDM-KS: no event for {}ms", _deviceId, kStallTimeoutMs);
            continue;
        }
        if (waitResult != WAIT_OBJECT_0 + 1) {
            mainlog->error(L"{} WDM-KS: WaitForMultipleObjects failed ({}). Stopping this output.",
                           _deviceId, GetLastError());
            break;
        }

        ZoneScopedN("WdmKsOutput::playThread");
        if (onPlayed()) {
            fillHalf();
            _clock.tick();
        }
    }

    _started = false;
}
