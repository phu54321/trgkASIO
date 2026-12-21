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

#ifndef TRGKASIO_WAVERTPIN_H
#define TRGKASIO_WAVERTPIN_H

#include "KsHeaders.h"
#include <cstdint>
#include <string>

/**
 * A WaveRT render pin with a cyclic buffer that notifies at its middle and
 * end. Methods returning DWORD return a Win32 error code, and failedStep()
 * names the KS request that failed.
 */
class WaveRTPin {
public:
    WaveRTPin() = default;
    WaveRTPin(const WaveRTPin &) = delete;
    WaveRTPin &operator=(const WaveRTPin &) = delete;
    ~WaveRTPin();

    DWORD create(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format);

    /** Allocates the cyclic buffer, with notifications signaling notificationEvent(). */
    DWORD allocateBuffer(ULONG requestedBytes);

    DWORD run();
    void close();

    /** Current read position of the DMA, as a byte offset into the buffer. */
    bool position(ULONG *offset);

    const char *failedStep() const { return _failedStep; }
    uint8_t *buffer() const { return static_cast<uint8_t *>(_buffer.BufferAddress); }
    ULONG bufferBytes() const { return _buffer.ActualBufferSize; }
    bool needsMemoryBarrier() const { return _buffer.CallMemoryBarrier != FALSE; }
    HANDLE notificationEvent() const { return _event; }
    bool hasPositionRegister() const { return _positionRegister != nullptr; }
    /** Why there is no position register: the request's error, or ERROR_NOT_SUPPORTED for a width other than 32. */
    DWORD positionRegisterError() const { return _positionRegisterError; }
    /** Bytes the hardware fetches ahead of the DAC, from KSPROPERTY_RTAUDIO_HWLATENCY. */
    ULONG fifoBytes() const { return _hwLatency.FifoSize; }

private:
    DWORD setState(KSSTATE state);
    DWORD fail(const char *step, DWORD error);

    HANDLE _filter = INVALID_HANDLE_VALUE;
    HANDLE _pin = nullptr;
    HANDLE _event = nullptr;
    bool _eventRegistered = false;
    KSSTATE _state = KSSTATE_STOP;
    KSRTAUDIO_BUFFER _buffer{};
    KSRTAUDIO_HWLATENCY _hwLatency{};
    volatile ULONG *_positionRegister = nullptr;
    DWORD _positionRegisterError = ERROR_SUCCESS;
    const char *_failedStep = "";
};

#endif //TRGKASIO_WAVERTPIN_H
