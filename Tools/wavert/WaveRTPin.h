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

class WaveRTPin {
public:
    WaveRTPin() = default;
    WaveRTPin(const WaveRTPin &) = delete;
    WaveRTPin &operator=(const WaveRTPin &) = delete;
    ~WaveRTPin();

    /** Returns a Win32 error code. */
    DWORD create(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format);

    /**
     * Allocates the cyclic buffer with notifications at its middle and end,
     * which signal notificationEvent().
     */
    bool allocateBuffer(ULONG requestedBytes);

    bool run();
    void close();

    /** Current read position of the DMA, as a byte offset into the buffer. */
    bool position(ULONG *offset);

    uint8_t *buffer() const { return static_cast<uint8_t *>(_buffer.BufferAddress); }
    ULONG bufferBytes() const { return _buffer.ActualBufferSize; }
    bool needsMemoryBarrier() const { return _buffer.CallMemoryBarrier != FALSE; }
    HANDLE notificationEvent() const { return _event; }
    const wchar_t *positionSource() const { return _positionRegister ? L"position register" : L"KSPROPERTY_AUDIO_POSITION"; }
    /** Bytes the hardware fetches ahead of the DAC, from KSPROPERTY_RTAUDIO_HWLATENCY. */
    ULONG fifoBytes() const { return _hwLatency.FifoSize; }

private:
    bool setState(KSSTATE state);

    HANDLE _filter = INVALID_HANDLE_VALUE;
    HANDLE _pin = nullptr;
    HANDLE _event = nullptr;
    bool _eventRegistered = false;
    KSSTATE _state = KSSTATE_STOP;
    KSRTAUDIO_BUFFER _buffer{};
    KSRTAUDIO_HWLATENCY _hwLatency{};
    volatile ULONG *_positionRegister = nullptr;
};

#endif //TRGKASIO_WAVERTPIN_H
