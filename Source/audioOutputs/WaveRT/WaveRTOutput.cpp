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

#include "WaveRTOutput.h"
#include "KsFilter.h"
#include "WaveRTCursor.h"
#include <Audioclient.h>
#include <avrt.h>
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
    // The position moves in steps of up to a millisecond, which is an error of
    // about 17ppm over a minute.
    constexpr double kClockMinSpanSec = 60;
    constexpr DWORD kStallTimeoutMs = 500;

    // Opening the device in WASAPI exclusive mode makes the audio engine close
    // its pin, which stays free once the client is released.
    bool preemptAudioEngine(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefPtr &pref,
                            int sampleRate, WAVEFORMATEXTENSIBLE *format) {
        std::shared_ptr<IAudioClient> client;
        return FindOutputStreamFormat(pDevice, pref, sampleRate, WASAPIMode::Exclusive, format, &client);
    }
}

WaveRTOutput::WaveRTOutput(const std::shared_ptr<IMMDevice> &pDevice,
                           const UserPrefPtr &pref,
                           int sampleRate,
                           UINT32 inputBufferSize,
                           size_t bufferFrames,
                           bool direct,
                           SynchronizedClock &clock)
        : AudioOutput(pref->channelCount, sampleRate), _direct(direct), _pref(pref),
          _requestedBufferFrames(bufferFrames), _pDevice(pDevice),
          _inputBufferSize(inputBufferSize), _clock(clock) {
    ZoneScoped;
    _deviceId = getDeviceId(pDevice);

    // Gives the format WASAPI exclusive mode would use, which the driver supports.
    if (!preemptAudioEngine(pDevice, pref, sampleRate, &_waveFormat)) {
        throw AppException("WaveRT: no exclusive stream format");
    }
    openPin();

    _ring = std::make_unique<OutputRing>(_channelNum, sampleRate, _inputBufferSize,
                                         (_inputBufferSize + _bufferFrames) * 2);

    if (_direct) {
        startStream();
    } else {
        _stopEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        _playThread = std::thread(&WaveRTOutput::playThread, this);
    }
}

WaveRTOutput::~WaveRTOutput() {
    ZoneScoped;
    if (_playThread.joinable()) {
        SetEvent(_stopEvent);
        _playThread.join();
    }
    if (_stopEvent) CloseHandle(_stopEvent);
    _pin.close();
}

void WaveRTOutput::openPin() {
    std::vector<std::wstring> filters;
    auto pins = findRenderPins(_pDevice.get(), &filters);
    for (auto &filter: filters) mainlog->debug(L"{} WaveRT: filter {}", _deviceId, filter);
    if (pins.empty()) {
        mainlog->error(L"{} WaveRT: no looped streaming render pin", _deviceId);
        throw AppException("WaveRT: no render pin");
    }

    // Pins come in filter order, which puts the host pin before offload pins,
    // so a busy pin is preempted rather than skipped.
    for (auto &pin: pins) {
        if (!pin.loopedStreaming) continue;
        DWORD error = _pin.create(pin.filterPath, pin.pinId, _waveFormat);
        if (error != ERROR_SUCCESS) {
            mainlog->info(L"{} WaveRT: pin {} busy ({}), preempting the audio engine", _deviceId, pin.pinId, error);
            WAVEFORMATEXTENSIBLE format;
            preemptAudioEngine(_pDevice, _pref, _sampleRate, &format);
            error = _pin.create(pin.filterPath, pin.pinId, _waveFormat);
        }
        if (error == ERROR_SUCCESS) {
            mainlog->info(L"{} WaveRT: opened pin {} \"{}\" on {}", _deviceId, pin.pinId, pin.name, pin.filterPath);
            allocateBuffer();
            return;
        }
        mainlog->warn(L"{} WaveRT: cannot open pin {}: {} failed ({})", _deviceId, pin.pinId,
                      utf8_to_wstring(_pin.failedStep()), error);
    }
    throw AppException("WaveRT: cannot open a render pin");
}

void WaveRTOutput::allocateBuffer() {
    const ULONG frameBytes = _waveFormat.Format.nBlockAlign;
    // Even, so that the two notifications split the buffer into equal halves.
    size_t requested = (_requestedBufferFrames + 1) & ~(size_t) 1;
    if (DWORD error = _pin.allocateBuffer((ULONG) requested * frameBytes)) {
        mainlog->error(L"{} WaveRT: {} failed ({})", _deviceId, utf8_to_wstring(_pin.failedStep()), error);
        throw AppException("WaveRT: cannot allocate the buffer");
    }
    _bufferFrames = _pin.bufferBytes() / frameBytes;
    mainlog->info(L"{} WaveRT: buffer {} frames (requested {}), position from {}, FIFO {} bytes",
                  _deviceId, _bufferFrames, requested,
                  _pin.hasPositionRegister()
                  ? std::wstring(L"position register")
                  : fmt::format(L"KSPROPERTY_AUDIO_POSITION (no position register: {})", _pin.positionRegisterError()),
                  _pin.fifoBytes());
    if (_bufferFrames < 2 || _bufferFrames % 2) {
        throw AppException("WaveRT: the driver gave a buffer that doesn't split into halves");
    }
    // In direct mode each notification must come one ASIO buffer after the previous one.
    if (_direct && _bufferFrames != 2 * (size_t) _inputBufferSize) {
        throw AppException("WaveRT direct: the driver changed the buffer size");
    }
}

void WaveRTOutput::startStream() {
    _cursor = std::make_unique<WaveRTCursor>(_bufferFrames);
    auto prefill = _cursor->planFill();
    writeSilence(prefill.start, prefill.frames);
    _cursor->commit(prefill);
    if (_pin.needsMemoryBarrier()) MemoryBarrier();
    {
        // The play position starts over.
        std::lock_guard guard(_clockMutex);
        _clockFirst.reset();
        _clockAnchor.reset();
    }
    if (DWORD error = _pin.run()) {
        mainlog->error(L"{} WaveRT: {} failed ({})", _deviceId, utf8_to_wstring(_pin.failedStep()), error);
        throw AppException("WaveRT: cannot start the pin");
    }
    _lastNotificationTime = accurateTime();
    _started = true;
}

void WaveRTOutput::restartStream() {
    ZoneScoped;
    _started = false;
    _pin.close();
    try {
        openPin();
        startStream();
        mainlog->info(L"{} WaveRT: restarted the pin", _deviceId);
    } catch (AppException &e) {
        _pin.close();
        mainlog->error(L"{} WaveRT: cannot restart the pin ({}). Stopping this output.",
                       _deviceId, utf8_to_wstring(e.what()));
    }
}

bool WaveRTOutput::onNotification() {
    double now = accurateTime();
    double interval = now - _lastNotificationTime;
    _lastNotificationTime = now;

    // Each notification fills the half that just played. Notifications come
    // every half buffer, so a whole buffer without one means one was missed
    // and the halves are out of step; only a fresh start brings them back.
    if (interval * _sampleRate > (double) _bufferFrames) {
        mainlog->warn(L"{} WaveRT: {:.2f}ms since the previous notification (buffer {:.2f}ms), "
                      L"restarting the pin", _deviceId, interval * 1000, 1000.0 * _bufferFrames / _sampleRate);
        restartStream();
        return false;
    }

    // The position only feeds the latency and device clock measurements.
    ULONG offset;
    if (_pin.position(&offset)) {
        _cursor->updatePosition(offset / _waveFormat.Format.nBlockAlign, interval * _sampleRate);
        ClockSample sample{now, (double) _cursor->played()};
        std::lock_guard guard(_clockMutex);
        if (!_clockFirst) _clockFirst = sample;
        if (!_clockAnchor && sample.time - _clockFirst->time >= kClockSettleSec) _clockAnchor = sample;
        _clockLatest = sample;
    }
    return true;
}

void WaveRTOutput::fillHalf() {
    ZoneScoped;
    auto &cursor = *_cursor;
    uint64_t queued = cursor.written() > cursor.played() ? cursor.written() - cursor.played() : 0;
    WaveRTCursor::Fill fill{cursor.written(), _bufferFrames / 2, queued, false};

    const size_t frameBytes = _waveFormat.Format.nBlockAlign;
    uint64_t offset = fill.start % _bufferFrames;
    OutputRing::Destination destination{_pin.buffer() + offset * frameBytes, fill.frames};
    bool taken = _ring->take(&destination, 1, _waveFormat.Format.wBitsPerSample / 8,
                             (double) queued, _lastNotificationTime);
    if (taken) {
        _playedSampleCount += (int64_t) fill.frames;
    } else {
        writeSilence(fill.start, fill.frames);
    }
    if (_pin.needsMemoryBarrier()) MemoryBarrier();
    cursor.commit(fill);

    if (!taken) {
        mainlog->warn(L"{} [----------] Skipped pushing to WaveRT", _deviceId);
    }
}

void WaveRTOutput::pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    ZoneScoped;
    if (!_started) return;
    if (buffer.size() != (size_t) _channelNum || buffer[0].size() != _inputBufferSize) {
        mainlog->error(L"{} WaveRT: invalid buffer {}x{}, expected {}x{}", _deviceId,
                       buffer.size(), buffer.empty() ? 0 : buffer[0].size(), _channelNum, _inputBufferSize);
        return;
    }
    if (!_ring->push(buffer, hostTime)) {
        mainlog->warn(L"{} [++++++++++] Write overflow!", _deviceId);
        return;
    }
    // The block just pushed is exactly the half that just played.
    if (_direct) fillHalf();
}

bool WaveRTOutput::hostClockTick() {
    return _started && onNotification();
}

std::optional<double> WaveRTOutput::deviceRatePpm() {
    std::lock_guard guard(_clockMutex);
    if (!_clockAnchor) return std::nullopt;
    double elapsed = _clockLatest.time - _clockAnchor->time;
    if (elapsed < kClockMinSpanSec) return std::nullopt;
    double rate = (_clockLatest.frames - _clockAnchor->frames) / elapsed;
    return (rate / _sampleRate - 1) * 1e6;
}

void WaveRTOutput::writeSilence(uint64_t start, uint64_t frames) {
    const size_t frameBytes = _waveFormat.Format.nBlockAlign;
    for (uint64_t i = 0; i < frames;) {
        uint64_t offset = (start + i) % _bufferFrames;
        uint64_t count = std::min(frames - i, _bufferFrames - offset);
        memset(_pin.buffer() + offset * frameBytes, 0, count * frameBytes);
        i += count;
    }
}

void WaveRTOutput::playThread() {
    ComInitializer comInitializer;

    DWORD taskIndex = 0;
    if (AvSetMmThreadCharacteristics(TEXT("Pro Audio"), &taskIndex)) {
        mainlog->info(L"{} WaveRT play thread joined MMCSS Pro Audio (task index {})", _deviceId, taskIndex);
    } else {
        mainlog->error(L"{} AvSetMmThreadCharacteristics failed ({})", _deviceId, GetLastError());
    }

    try {
        startStream();
    } catch (AppException &e) {
        mainlog->error(L"{} WaveRT: {}. Stopping this output.", _deviceId, utf8_to_wstring(e.what()));
        return;
    }

    while (true) {
        // A restart replaces the notification event.
        HANDLE events[2] = {_stopEvent, _pin.notificationEvent()};
        DWORD waitResult = WaitForMultipleObjects(2, events, FALSE, kStallTimeoutMs);
        if (waitResult == WAIT_OBJECT_0) break;
        if (waitResult == WAIT_TIMEOUT) {
            mainlog->warn(L"{} WaveRT: no notification for {}ms", _deviceId, kStallTimeoutMs);
            continue;
        }
        if (waitResult != WAIT_OBJECT_0 + 1) {
            mainlog->error(L"{} WaveRT: WaitForMultipleObjects failed ({}). Stopping this output.",
                           _deviceId, GetLastError());
            break;
        }

        ZoneScopedN("WaveRTOutput::playThread");
        if (onNotification()) {
            fillHalf();
            _clock.tick();
        } else if (!_started) {
            break;
        }
    }

    _started = false;
}
