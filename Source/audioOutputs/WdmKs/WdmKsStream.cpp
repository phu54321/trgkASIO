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

#include "WdmKsStream.h"
#include "KsFilter.h"
#include "KsStreamingStream.h"
#include "WaveRTStream.h"
#include <Audioclient.h>

#include "../WASAPIOutput/createOutputIAudioClient.h"
#include "../../utils/AppException.h"
#include "../../wasapi/WASAPIUtils.h"
#include "../../logging/logger.h"
#include "../../utils/utf8convert.h"

namespace {
    // Opening the device in WASAPI exclusive mode makes the audio engine close
    // its pin, which stays free once the client is released. Some drivers refuse
    // short periods, so the minimum is followed by 20ms and 50ms.
    void preemptAudioEngine(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                            int sampleRate) {
        const REFERENCE_TIME periods[] = {0, 200000, 500000};
        for (auto period: periods) {
            std::shared_ptr<IAudioClient> client;
            if (FindOutputStreamFormat(pDevice, pref, sampleRate, WASAPIMode::Exclusive, nullptr, &client, period)) {
                return;
            }
        }
        mainlog->warn(L"{} WDM-KS: cannot open the device in WASAPI exclusive mode to preempt the audio engine",
                      getDeviceId(pDevice));
    }
}

std::unique_ptr<HalfStream> openWdmKsStream(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                                            int sampleRate, size_t halfFrames, KsTransport transport) {
    auto deviceId = getDeviceId(pDevice);

    // The format WASAPI exclusive mode would use, which the driver supports.
    WAVEFORMATEXTENSIBLE waveFormat;
    if (!FindExclusiveFormat(pDevice, pref->channelCount, sampleRate, &waveFormat)) {
        throw AppException("WDM-KS: no exclusive stream format");
    }

    std::vector<std::wstring> filters;
    auto pins = findRenderPins(pDevice.get(), &filters);
    for (auto &filter: filters) mainlog->debug(L"{} WDM-KS: filter {}", deviceId, filter);
    if (pins.empty()) {
        mainlog->error(L"{} WDM-KS: no streaming render pin", deviceId);
        throw AppException("WDM-KS: no render pin");
    }

    // Pins come in filter order, which puts the host pin before offload pins,
    // so a busy pin is preempted rather than skipped.
    bool looped = transport == KsTransport::WaveRT;
    for (auto &pin: pins) {
        if (looped ? !pin.loopedStreaming : !pin.standardStreaming) continue;
        std::unique_ptr<KsHalfStream> stream;
        if (looped) stream = std::make_unique<WaveRTStream>();
        else stream = std::make_unique<KsStreamingStream>();
        DWORD error = stream->open(pin.filterPath, pin.pinId, waveFormat, halfFrames);
        if (error == ERROR_NO_SYSTEM_RESOURCES) {
            mainlog->info(L"{} WDM-KS: pin {} busy, preempting the audio engine", deviceId, pin.pinId);
            preemptAudioEngine(pDevice, pref, sampleRate);
            error = stream->open(pin.filterPath, pin.pinId, waveFormat, halfFrames);
        }
        if (error != ERROR_SUCCESS) {
            mainlog->warn(L"{} WDM-KS: cannot open pin {} through {}: {} failed ({})", deviceId, pin.pinId,
                          stream->name(), utf8_to_wstring(stream->failedStep()), error);
            continue;
        }

        mainlog->info(L"{} WDM-KS: opened pin {} \"{}\" on {} through {}, halves of {} frames",
                      deviceId, pin.pinId, pin.name, pin.filterPath, stream->name(), stream->halfFrames());
        if (stream->halfFrames() != halfFrames) {
            stream->close();
            throw AppException(fmt::format("WDM-KS: the driver made the halves {} frames, not {}",
                                           stream->halfFrames(), halfFrames));
        }
        return stream;
    }
    throw AppException(looped ? "WDM-KS: cannot open a render pin through WaveRT"
                              : "WDM-KS: cannot open a render pin through KS streaming");
}
