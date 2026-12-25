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

#ifndef TRGKASIO_WASAPIEXCLUSIVESTREAM_H
#define TRGKASIO_WASAPIEXCLUSIVESTREAM_H

#include <memory>
#include <vector>
#include <mmdeviceapi.h>
#include <Audioclient.h>
#include "audioOutputs/Direct/HalfStream.h"
#include "pref/UserPref.h"

/**
 * WASAPI exclusive mode, event driven, with a period of one half. WASAPI
 * hands out one period to fill per event, which plays after the one playing;
 * the halves are those two periods in turn.
 */
class WasapiExclusiveStream : public HalfStream {
public:
    /**
     * Opens the device with a period of exactly `halfFrames`.
     * @throws AppException if the device can't take that period, or can't be opened in exclusive mode
     */
    static std::unique_ptr<HalfStream> open(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                                            int sampleRate, size_t halfFrames);

    ~WasapiExclusiveStream() override;

    DWORD start() override;
    void close() override;
    const WAVEFORMATEXTENSIBLE &format() const override { return _format; }
    size_t halfFrames() const override { return _halfFrames; }
    uint8_t *half(int index) override;
    HANDLE playedEvent(int) const override { return _event; }
    DWORD submit(int index) override;
    // WASAPI hands out the next period itself, so a missed event can't put
    // the halves out of step.
    bool sharesOneEvent() const override { return false; }
    const wchar_t *name() const override { return L"WASAPI exclusive"; }
    const char *failedStep() const override { return _failedStep; }

private:
    WasapiExclusiveStream() = default;

    DWORD fail(const char *step, HRESULT hr);

    std::shared_ptr<IAudioClient> _client;
    std::shared_ptr<IAudioRenderClient> _render;
    HANDLE _event = nullptr;
    WAVEFORMATEXTENSIBLE _format{};
    size_t _halfFrames = 0;
    bool _running = false;
    // Written instead when GetBuffer fails, which submit() then reports.
    std::vector<uint8_t> _scratch;
    HRESULT _getBufferError = S_OK;
    const char *_failedStep = "";
};

#endif //TRGKASIO_WASAPIEXCLUSIVESTREAM_H
