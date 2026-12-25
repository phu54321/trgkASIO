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

#ifndef TRGKASIO_WDMKSSTREAM_H
#define TRGKASIO_WDMKSSTREAM_H

#include <memory>
#include <mmdeviceapi.h>
#include "audioOutputs/Direct/HalfStream.h"
#include "pref/UserPref.h"

enum class KsTransport {
    // The device reads the buffer in place.
    WaveRT,
    // Buffers are handed to the driver, which may queue them further.
    Standard,
};

/**
 * Opens the first render pin of the device's KS filters that can stream through
 * `transport` with halves of exactly `halfFrames`. A pin the audio engine holds
 * is freed by opening the device in WASAPI exclusive mode for a moment. The
 * format is the one WASAPI exclusive mode would use.
 * @throws AppException if no pin can be opened
 */
std::unique_ptr<HalfStream> openWdmKsStream(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                                            int sampleRate, size_t halfFrames, KsTransport transport);

#endif //TRGKASIO_WDMKSSTREAM_H
