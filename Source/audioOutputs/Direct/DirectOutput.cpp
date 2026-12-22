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

#include "DirectOutput.h"
#include <cstring>

#include "../../utils/accurateTime.h"
#include "../../utils/logger.h"
#include "../../utils/utf8convert.h"
#include "tracy/Tracy.hpp"

DirectOutput::DirectOutput(std::wstring deviceId, std::unique_ptr<HalfStream> stream, int channelCount,
                           int sampleRate)
        : AudioOutput(channelCount, sampleRate), _deviceId(std::move(deviceId)), _stream(std::move(stream)),
          _halfFrames(_stream->halfFrames()) {
    ZoneScoped;
    _ring = std::make_unique<OutputRing>(_channelNum, sampleRate, (UINT32) _halfFrames, 6 * _halfFrames);
}

bool DirectOutput::startHostClock() {
    ZoneScoped;
    if (_startCalled) return true;
    _startCalled = true;
    // Reopening wouldn't help a stream that doesn't start, so it stays off.
    if (DWORD error = _stream->start()) {
        mainlog->error(L"{} {}: {} failed ({})", _deviceId, _stream->name(),
                       utf8_to_wstring(_stream->failedStep()), error);
        return false;
    }
    _lastPlayedTime = accurateTime();
    _started = true;
    return true;
}

DirectOutput::~DirectOutput() {
    ZoneScoped;
    _stream->close();
}

void DirectOutput::stopForReopen() {
    mainlog->warn(L"{} {}: stopping, asking for the outputs to be reopened", _deviceId, _stream->name());
    _started = false;
    _reopenRequested = true;
}

bool DirectOutput::onPlayed() {
    double now = accurateTime();
    double interval = now - _lastPlayedTime;
    _lastPlayedTime = now;

    // Events come every half buffer, so a whole buffer without one means one
    // was missed. When both halves share an event, the halves are then out of
    // step, and only a fresh start brings them back.
    if (_stream->sharesOneEvent() && interval * _sampleRate > (double) (2 * _halfFrames)) {
        mainlog->warn(L"{} {}: {:.2f}ms since the previous event (buffer {:.2f}ms)", _deviceId, _stream->name(),
                      interval * 1000, 1000.0 * 2 * _halfFrames / _sampleRate);
        stopForReopen();
        return false;
    }
    return true;
}

void DirectOutput::fillHalf() {
    ZoneScoped;
    // The other half is still to play.
    const auto &format = _stream->format().Format;
    OutputRing::Destination destination{_stream->half(_next), _halfFrames};
    bool taken = _ring->take(&destination, 1, format.wBitsPerSample / 8, (double) _halfFrames, _lastPlayedTime);
    if (taken) {
        _playedSampleCount += (int64_t) _halfFrames;
    } else {
        memset(destination.data, 0, _halfFrames * format.nBlockAlign);
    }
    DWORD error = _stream->submit(_next);
    _next ^= 1;

    if (!taken) {
        mainlog->warn(L"{} [----------] Skipped pushing to {}", _deviceId, _stream->name());
    }
    if (error != ERROR_SUCCESS) {
        mainlog->error(L"{} {}: {} failed ({})", _deviceId, _stream->name(),
                       utf8_to_wstring(_stream->failedStep()), error);
        stopForReopen();
    }
}

void DirectOutput::pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    ZoneScoped;
    if (!_started) return;
    if (buffer.size() != (size_t) _channelNum || buffer[0].size() != _halfFrames) {
        mainlog->error(L"{} {}: invalid buffer {}x{}, expected {}x{}", _deviceId, _stream->name(),
                       buffer.size(), buffer.empty() ? 0 : buffer[0].size(), _channelNum, _halfFrames);
        return;
    }
    // Without an event, as when the poll timer stands in for missing events,
    // both halves are still the device's.
    if (!_halfPlayed) return;
    _halfPlayed = false;
    if (!_ring->push(buffer, hostTime)) {
        mainlog->warn(L"{} [++++++++++] Write overflow!", _deviceId);
        return;
    }
    // The block just pushed is exactly the half that just played.
    fillHalf();
}

bool DirectOutput::hostClockTick() {
    _halfPlayed = _started && onPlayed();
    return _halfPlayed;
}
