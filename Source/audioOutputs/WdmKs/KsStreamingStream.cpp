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

#include "KsStreamingStream.h"
#include "KsFilter.h"
#include <cstring>

KsStreamingStream::~KsStreamingStream() {
    close();
}

DWORD KsStreamingStream::fail(const char *step, DWORD error) {
    _failedStep = step;
    return error;
}

DWORD KsStreamingStream::open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
                              size_t halfFrames) {
    close();
    _filter = openKsFilter(filterPath);
    if (_filter == INVALID_HANDLE_VALUE) return fail("CreateFile(filter)", GetLastError());
    if (DWORD error = ksCreateAudioPin(_filter, pinId, format, KSINTERFACE_STANDARD_STREAMING, &_pin)) {
        close();
        return fail("KsCreatePin", error);
    }

    _format = format;
    _halfFrames = halfFrames;
    _halfBytes = halfFrames * format.Format.nBlockAlign;
    for (auto &packet: _packets) {
        // Page aligned, which satisfies any alignment the driver's framing asks for.
        packet.data = static_cast<uint8_t *>(VirtualAlloc(nullptr, _halfBytes, MEM_COMMIT | MEM_RESERVE,
                                                          PAGE_READWRITE));
        packet.overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!packet.data || !packet.overlapped.hEvent) {
            DWORD error = GetLastError();
            close();
            return fail("VirtualAlloc/CreateEvent", error);
        }
    }
    return ERROR_SUCCESS;
}

DWORD KsStreamingStream::start() {
    // Queue both packets before running, so the device starts with a full buffer.
    if (DWORD error = ksSetPinState(_pin, &_state, KSSTATE_PAUSE)) return fail("KSPROPERTY_CONNECTION_STATE", error);
    for (int i = 0; i < 2; i++) {
        memset(_packets[i].data, 0, _halfBytes);
        if (DWORD error = submit(i)) return error;
    }
    if (DWORD error = ksSetPinState(_pin, &_state, KSSTATE_RUN)) return fail("KSPROPERTY_CONNECTION_STATE", error);
    return ERROR_SUCCESS;
}

DWORD KsStreamingStream::submit(int index) {
    auto &packet = _packets[index];
    DWORD bytes;
    if (packet.pending) {
        packet.pending = false;
        if (!GetOverlappedResult(_pin, &packet.overlapped, &bytes, FALSE)) {
            return fail("IOCTL_KS_WRITE_STREAM (completion)", GetLastError());
        }
    }

    packet.header = {};
    packet.header.Size = sizeof(KSSTREAM_HEADER);
    packet.header.PresentationTime.Numerator = 1;
    packet.header.PresentationTime.Denominator = 1;
    packet.header.FrameExtent = (ULONG) _halfBytes;
    packet.header.DataUsed = (ULONG) _halfBytes;
    packet.header.Data = packet.data;
    ResetEvent(packet.overlapped.hEvent);

    // The header goes in the output buffer for IOCTL_KS_WRITE_STREAM.
    if (!DeviceIoControl(_pin, IOCTL_KS_WRITE_STREAM, nullptr, 0, &packet.header, sizeof(packet.header),
                         nullptr, &packet.overlapped)) {
        DWORD error = GetLastError();
        if (error != ERROR_IO_PENDING) return fail("IOCTL_KS_WRITE_STREAM", error);
    }
    packet.pending = true;
    return ERROR_SUCCESS;
}

void KsStreamingStream::close() {
    if (_pin) {
        // Stopping makes the driver give back the packets it holds.
        ksSetPinState(_pin, &_state, KSSTATE_STOP);
        CancelIoEx(_pin, nullptr);
        for (auto &packet: _packets) {
            if (packet.pending) {
                DWORD bytes;
                GetOverlappedResult(_pin, &packet.overlapped, &bytes, TRUE);
                packet.pending = false;
            }
        }
        CloseHandle(_pin);
        _pin = nullptr;
    }
    for (auto &packet: _packets) {
        if (packet.data) VirtualFree(packet.data, 0, MEM_RELEASE);
        if (packet.overlapped.hEvent) CloseHandle(packet.overlapped.hEvent);
        packet = Packet{};
    }
    if (_filter != INVALID_HANDLE_VALUE) {
        CloseHandle(_filter);
        _filter = INVALID_HANDLE_VALUE;
    }
    _state = KSSTATE_STOP;
}
