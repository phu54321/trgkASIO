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

#include "WaveRTPin.h"
#include "KsFilter.h"

WaveRTPin::~WaveRTPin() {
    close();
}

DWORD WaveRTPin::fail(const char *step, DWORD error) {
    _failedStep = step;
    return error;
}

DWORD WaveRTPin::create(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format) {
    close();
    _filter = openKsFilter(filterPath);
    if (_filter == INVALID_HANDLE_VALUE) return fail("CreateFile(filter)", GetLastError());

    DWORD error = ksCreateAudioPin(_filter, pinId, format, KSINTERFACE_STANDARD_LOOPED_STREAMING, &_pin);
    if (error != ERROR_SUCCESS) {
        close();
        return fail("KsCreatePin", error);
    }
    return ERROR_SUCCESS;
}

DWORD WaveRTPin::allocateBuffer(ULONG requestedBytes) {
    KSRTAUDIO_BUFFER_PROPERTY_WITH_NOTIFICATION request{};
    request.Property.Set = KSPROPSETID_RtAudio;
    request.Property.Id = KSPROPERTY_RTAUDIO_BUFFER_WITH_NOTIFICATION;
    request.Property.Flags = KSPROPERTY_TYPE_GET;
    request.BaseAddress = nullptr;
    request.RequestedBufferSize = requestedBytes;
    request.NotificationCount = 2;
    ULONG returned;
    DWORD error = ksIoctl(_pin, IOCTL_KS_PROPERTY, &request, sizeof(request), &_buffer, sizeof(_buffer), &returned);
    if (error != ERROR_SUCCESS) return fail("KSPROPERTY_RTAUDIO_BUFFER_WITH_NOTIFICATION", error);

    _event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!_event) return fail("CreateEvent", GetLastError());
    KSRTAUDIO_NOTIFICATION_EVENT_PROPERTY eventRequest{};
    eventRequest.Property.Set = KSPROPSETID_RtAudio;
    eventRequest.Property.Id = KSPROPERTY_RTAUDIO_REGISTER_NOTIFICATION_EVENT;
    eventRequest.Property.Flags = KSPROPERTY_TYPE_GET;
    eventRequest.NotificationEvent = _event;
    error = ksIoctl(_pin, IOCTL_KS_PROPERTY, &eventRequest, sizeof(eventRequest), nullptr, 0, &returned);
    if (error != ERROR_SUCCESS) return fail("KSPROPERTY_RTAUDIO_REGISTER_NOTIFICATION_EVENT", error);
    _eventRegistered = true;

    // The position register is optional; KSPROPERTY_AUDIO_POSITION is the fallback.
    KSRTAUDIO_HWREGISTER_PROPERTY registerRequest{};
    registerRequest.Property.Set = KSPROPSETID_RtAudio;
    registerRequest.Property.Id = KSPROPERTY_RTAUDIO_POSITIONREGISTER;
    registerRequest.Property.Flags = KSPROPERTY_TYPE_GET;
    registerRequest.BaseAddress = nullptr;
    KSRTAUDIO_HWREGISTER hwRegister{};
    _positionRegisterError = ksIoctl(_pin, IOCTL_KS_PROPERTY, &registerRequest, sizeof(registerRequest),
                                     &hwRegister, sizeof(hwRegister), &returned);
    if (_positionRegisterError == ERROR_SUCCESS) {
        if (hwRegister.Width == 32) {
            _positionRegister = static_cast<volatile ULONG *>(hwRegister.Register);
        } else {
            _positionRegisterError = ERROR_NOT_SUPPORTED;
        }
    }

    ksGetProperty(_pin, KSPROPSETID_RtAudio, KSPROPERTY_RTAUDIO_HWLATENCY, &_hwLatency, sizeof(_hwLatency));
    return ERROR_SUCCESS;
}

DWORD WaveRTPin::run() {
    DWORD error = ksSetPinState(_pin, &_state, KSSTATE_RUN);
    return error == ERROR_SUCCESS ? error : fail("KSPROPERTY_CONNECTION_STATE", error);
}

void WaveRTPin::close() {
    if (_pin) {
        ksSetPinState(_pin, &_state, KSSTATE_STOP);
        if (_eventRegistered) {
            KSRTAUDIO_NOTIFICATION_EVENT_PROPERTY eventRequest{};
            eventRequest.Property.Set = KSPROPSETID_RtAudio;
            eventRequest.Property.Id = KSPROPERTY_RTAUDIO_UNREGISTER_NOTIFICATION_EVENT;
            eventRequest.Property.Flags = KSPROPERTY_TYPE_GET;
            eventRequest.NotificationEvent = _event;
            ULONG returned;
            ksIoctl(_pin, IOCTL_KS_PROPERTY, &eventRequest, sizeof(eventRequest), nullptr, 0, &returned);
            _eventRegistered = false;
        }
        // Closing the pin also unmaps the buffer.
        CloseHandle(_pin);
        _pin = nullptr;
    }
    if (_event) {
        CloseHandle(_event);
        _event = nullptr;
    }
    if (_filter != INVALID_HANDLE_VALUE) {
        CloseHandle(_filter);
        _filter = INVALID_HANDLE_VALUE;
    }
    _buffer = {};
    _hwLatency = {};
    _positionRegister = nullptr;
    _positionRegisterError = ERROR_SUCCESS;
    _state = KSSTATE_STOP;
}

bool WaveRTPin::position(ULONG *offset) {
    if (_positionRegister) {
        *offset = *_positionRegister % _buffer.ActualBufferSize;
        return true;
    }
    KSAUDIO_POSITION audioPosition{};
    if (ksGetProperty(_pin, KSPROPSETID_Audio, KSPROPERTY_AUDIO_POSITION, &audioPosition, sizeof(audioPosition)) != ERROR_SUCCESS) {
        return false;
    }
    *offset = static_cast<ULONG>(audioPosition.PlayOffset % _buffer.ActualBufferSize);
    return true;
}
