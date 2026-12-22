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

#include "WaveRTStream.h"
#include <cstring>

DWORD WaveRTStream::open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
                         size_t halfFrames) {
    _failedStep = nullptr;
    _format = format;
    _frameBytes = format.Format.nBlockAlign;
    if (DWORD error = _pin.create(filterPath, pinId, format)) return error;
    if (DWORD error = _pin.allocateBuffer((ULONG) (2 * halfFrames * _frameBytes))) {
        _pin.close();
        return error;
    }
    size_t frames = _pin.bufferBytes() / _frameBytes;
    // The notifications at the middle and the end split the buffer into halves.
    if (frames < 2 || frames % 2) {
        _pin.close();
        _failedStep = "KSPROPERTY_RTAUDIO_BUFFER_WITH_NOTIFICATION (odd buffer size)";
        return ERROR_INVALID_DATA;
    }
    _halfFrames = frames / 2;
    return ERROR_SUCCESS;
}

DWORD WaveRTStream::start() {
    memset(_pin.buffer(), 0, 2 * _halfFrames * _frameBytes);
    if (_pin.needsMemoryBarrier()) MemoryBarrier();
    return _pin.run();
}

DWORD WaveRTStream::submit(int) {
    // The device reads the buffer in place.
    if (_pin.needsMemoryBarrier()) MemoryBarrier();
    return ERROR_SUCCESS;
}
