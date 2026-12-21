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

#ifndef TRGKASIO_KSFILTER_H
#define TRGKASIO_KSFILTER_H

#include "KsHeaders.h"
#include <mmdeviceapi.h>
#include <string>
#include <vector>

/**
 * Synchronous DeviceIoControl on a KS handle opened with FILE_FLAG_OVERLAPPED.
 * Returns a Win32 error code. On ERROR_MORE_DATA, *returned is the required size.
 */
DWORD ksIoctl(HANDLE handle, DWORD code, void *in, ULONG inSize, void *out, ULONG outSize, ULONG *returned);

DWORD ksGetProperty(HANDLE handle, const GUID &set, ULONG id, void *out, ULONG outSize);
DWORD ksSetProperty(HANDLE handle, const GUID &set, ULONG id, void *in, ULONG inSize);

HANDLE openKsFilter(const std::wstring &path);

/**
 * Creates an audio pin on an open filter with KsCreatePin.
 * @param interfaceId KSINTERFACE_STANDARD_STREAMING or KSINTERFACE_STANDARD_LOOPED_STREAMING
 * @return a Win32 error code
 */
DWORD ksCreateAudioPin(HANDLE filter, ULONG pinId, const WAVEFORMATEXTENSIBLE &format, ULONG interfaceId,
                       HANDLE *pin);

/** Moves a pin through the states between its current one and `to`, one step at a time. */
DWORD ksSetPinState(HANDLE pin, KSSTATE *current, KSSTATE to);

struct KsAudioRange {
    ULONG maximumChannels;
    ULONG minimumBitsPerSample;
    ULONG maximumBitsPerSample;
    ULONG minimumSampleFrequency;
    ULONG maximumSampleFrequency;
};

struct KsRenderPin {
    std::wstring filterPath;
    ULONG pinId;
    std::wstring name;
    KSPIN_CINSTANCES instances;
    std::vector<KsAudioRange> ranges;
    // KSINTERFACE_STANDARD_LOOPED_STREAMING: a WaveRT cyclic buffer.
    bool loopedStreaming;
    // KSINTERFACE_STANDARD_STREAMING: packets written with IOCTL_KS_WRITE_STREAM.
    bool standardStreaming;
};

/**
 * Finds the streaming sink pins that can render to the endpoint, by walking
 * from the endpoint through the device topology to the KS filters behind it.
 * A pin is listed if it supports looped or standard streaming.
 * Pins come in filter order. visitedFilters, if given, gets the filters walked.
 */
std::vector<KsRenderPin> findRenderPins(IMMDevice *endpoint, std::vector<std::wstring> *visitedFilters = nullptr);

#endif //TRGKASIO_KSFILTER_H
