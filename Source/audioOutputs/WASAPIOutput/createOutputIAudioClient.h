// Copyright (C) 2024 Hyunwoo Park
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


#ifndef TRGKASIO_CREATEOUTPUTIAUDIOCLIENT_H
#define TRGKASIO_CREATEOUTPUTIAUDIOCLIENT_H

#include <memory>
#include <mmdeviceapi.h>
#include <Audioclient.h>
#include "../../pref/UserPref.h"

const int BUFFER_SIZE_REQUEST_USEDEFAULT = -1;

enum class WASAPIMode {
    Exclusive,
    Shared
};

/**
 * Initializes an event-driven client in the first format the device takes,
 * 32-bit, 24-bit in 32 or 16-bit. In exclusive mode the period is
 * `exclusivePeriod` (100ns units) if given, else the device minimum; the
 * driver may round it up to its alignment.
 */
bool FindOutputStreamFormat(
        const std::shared_ptr<IMMDevice> &pDevice,
        UserPrefSnapshot pref,
        int sampleRate,
        WASAPIMode mode,
        WAVEFORMATEXTENSIBLE *pwfxt = nullptr,
        std::shared_ptr<IAudioClient> *ppAudioClient = nullptr,
        REFERENCE_TIME exclusivePeriod = 0);

/**
 * Finds the first format the driver takes in exclusive mode, 32-bit, 24-bit
 * in 32 or 16-bit, without opening a stream, so buffer and period limits
 * don't apply.
 */
bool FindExclusiveFormat(
        const std::shared_ptr<IMMDevice> &pDevice,
        UserPrefSnapshot pref,
        int sampleRate,
        WAVEFORMATEXTENSIBLE *pwfxt = nullptr);

#endif //TRGKASIO_CREATEOUTPUTIAUDIOCLIENT_H
