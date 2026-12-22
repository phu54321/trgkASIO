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

#ifndef TRGKASIO_WAVERTSTREAM_H
#define TRGKASIO_WAVERTSTREAM_H

#include "KsHalfStream.h"
#include "WaveRTPin.h"

/**
 * The halves of a WaveRT cyclic buffer, which the driver signals through one
 * event at its middle and its end.
 */
class WaveRTStream : public KsHalfStream {
public:
    DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
               size_t halfFrames) override;
    DWORD start() override;
    void close() override { _pin.close(); }
    const WAVEFORMATEXTENSIBLE &format() const override { return _format; }
    size_t halfFrames() const override { return _halfFrames; }
    uint8_t *half(int index) override { return _pin.buffer() + index * _halfFrames * _frameBytes; }
    HANDLE playedEvent(int) const override { return _pin.notificationEvent(); }
    DWORD submit(int index) override;
    bool sharesOneEvent() const override { return true; }
    const wchar_t *name() const override { return L"WaveRT"; }
    const char *failedStep() const override { return _failedStep ? _failedStep : _pin.failedStep(); }

private:
    WaveRTPin _pin;
    WAVEFORMATEXTENSIBLE _format{};
    size_t _frameBytes = 0;
    size_t _halfFrames = 0;
    const char *_failedStep = nullptr;
};

#endif //TRGKASIO_WAVERTSTREAM_H
