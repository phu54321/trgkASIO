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

#include "WasapiExclusiveStream.h"
#include <cmath>
#include <spdlog/fmt/fmt.h>

#include "createOutputIAudioClient.h"
#include "../../utils/AppException.h"
#include "../../wasapi/WASAPIUtils.h"
#include "../../logging/logger.h"
#include "../../utils/raiiUtils.h"

std::unique_ptr<HalfStream> WasapiExclusiveStream::open(const std::shared_ptr<IMMDevice> &pDevice,
                                                        const UserPrefSnapshot &pref, int sampleRate,
                                                        size_t halfFrames) {
    auto deviceId = getDeviceId(pDevice);
    // In 100ns units, which the driver turns back into frames by rounding.
    auto period = (REFERENCE_TIME) std::lround((double) halfFrames * 1e7 / sampleRate);

    {
        IAudioClient *probe = nullptr;
        if (FAILED(pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **) &probe)) || !probe) {
            throw AppException("WASAPI exclusive: cannot activate the device");
        }
        auto client = make_autorelease(probe);
        REFERENCE_TIME defaultPeriod, minimumPeriod;
        if (SUCCEEDED(client->GetDevicePeriod(&defaultPeriod, &minimumPeriod)) && period < minimumPeriod) {
            auto minimumFrames = (long) std::ceil((double) minimumPeriod * sampleRate / 1e7);
            mainlog->error(L"{} WASAPI exclusive: the ASIO buffer of {} frames is shorter than the "
                           L"device's minimum period of {} frames", deviceId, halfFrames, minimumFrames);
            throw AppException(fmt::format("the ASIO buffer of {} frames is shorter than the device's "
                                           "minimum period of {} frames", halfFrames, minimumFrames));
        }
    }

    std::unique_ptr<WasapiExclusiveStream> stream(new WasapiExclusiveStream());
    if (!FindOutputStreamFormat(pDevice, pref, sampleRate, WASAPIMode::Exclusive, &stream->_format,
                                &stream->_client, period)) {
        throw AppException("cannot open the device in WASAPI exclusive mode");
    }

    UINT32 bufferFrames = 0;
    if (FAILED(stream->_client->GetBufferSize(&bufferFrames)) || bufferFrames != halfFrames) {
        mainlog->error(L"{} WASAPI exclusive: the driver made the period {} frames, not {}", deviceId,
                       bufferFrames, halfFrames);
        throw AppException(fmt::format("the device can't take a period of {} frames", halfFrames));
    }
    stream->_halfFrames = halfFrames;

    stream->_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    IAudioRenderClient *render = nullptr;
    if (!stream->_event || FAILED(stream->_client->SetEventHandle(stream->_event)) ||
        FAILED(stream->_client->GetService(__uuidof(IAudioRenderClient), (void **) &render)) || !render) {
        throw AppException("WASAPI exclusive: cannot set up the event or the render client");
    }
    stream->_render = make_autorelease(render);
    stream->_scratch.resize(halfFrames * stream->_format.Format.nBlockAlign);

    mainlog->info(L"{} WASAPI exclusive: period of {} frames, {} bit", deviceId, halfFrames,
                  stream->_format.Format.wBitsPerSample);
    return stream;
}

WasapiExclusiveStream::~WasapiExclusiveStream() {
    close();
}

DWORD WasapiExclusiveStream::fail(const char *step, HRESULT hr) {
    _failedStep = step;
    return (DWORD) hr;
}

DWORD WasapiExclusiveStream::start() {
    // Exclusive mode wants the first period written before it starts.
    BYTE *data = nullptr;
    HRESULT hr = _render->GetBuffer((UINT32) _halfFrames, &data);
    if (FAILED(hr)) return fail("IAudioRenderClient::GetBuffer", hr);
    hr = _render->ReleaseBuffer((UINT32) _halfFrames, AUDCLNT_BUFFERFLAGS_SILENT);
    if (FAILED(hr)) return fail("IAudioRenderClient::ReleaseBuffer", hr);
    hr = _client->Start();
    if (FAILED(hr)) return fail("IAudioClient::Start", hr);
    _running = true;
    return ERROR_SUCCESS;
}

void WasapiExclusiveStream::close() {
    if (_running) {
        _client->Stop();
        _running = false;
    }
    _render = nullptr;
    _client = nullptr;
    if (_event) {
        CloseHandle(_event);
        _event = nullptr;
    }
}

uint8_t *WasapiExclusiveStream::half(int) {
    BYTE *data = nullptr;
    _getBufferError = _render->GetBuffer((UINT32) _halfFrames, &data);
    if (FAILED(_getBufferError) || !data) return _scratch.data();
    return data;
}

DWORD WasapiExclusiveStream::submit(int) {
    // AUDCLNT_E_DEVICE_INVALIDATED here means the device is gone.
    if (FAILED(_getBufferError)) return fail("IAudioRenderClient::GetBuffer", _getBufferError);
    HRESULT hr = _render->ReleaseBuffer((UINT32) _halfFrames, 0);
    if (FAILED(hr)) return fail("IAudioRenderClient::ReleaseBuffer", hr);
    return ERROR_SUCCESS;
}
