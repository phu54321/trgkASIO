// Copyright (C) 2024 Hyunwoo Park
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

//
// Created by whyask37 on 2024-11-27.
//

#include <Audioclient.h>
#include "WASAPIOutputLoopbackSource.h"
#include "CapturePacket.h"
#include "../../logging/logger.h"
#include "../../utils/raiiUtils.h"
#include <tracy/Tracy.hpp>
#include <algorithm>

#define REFTIMES_PER_SEC  10000000

WASAPIOutputLoopbackSource::WASAPIOutputLoopbackSource(const std::shared_ptr<IMMDevice> &pSourceDevice,
                                                       int channelCount, int sampleRate, int blockFrames,
                                                       double gain, std::function<void()> onFailure)
        : _onFailure(std::move(onFailure)), _pSourceDeviceId(getDeviceId(pSourceDevice)),
          _sampleRate(sampleRate), _channelCount(channelCount), _gain(gain) {


    IAudioClient *pAudioClient_ = nullptr;

    HRESULT hr = pSourceDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **) &pAudioClient_);
    if (FAILED(hr) || !pAudioClient_) {
        mainlog->error(L"{} WASAPIOutputLoopbackSource: pAudioClient->Activate failed: 0x{:08X}", _pSourceDeviceId,
                       (uint32_t) hr);
        throw AppException("Failed to create loopback device");
    }
    _pAudioClient = make_autorelease(pAudioClient_);

    hr = _pAudioClient->GetMixFormat(&_pwfx);
    if (FAILED(hr)) {
        throw AppException("GetMixFormat failed");
    }

    WAVEFORMATEXTENSIBLE waveFormat = {0};
    waveFormat.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    waveFormat.Format.nChannels = channelCount;
    waveFormat.Format.nSamplesPerSec = _pwfx->nSamplesPerSec;
    waveFormat.Format.wBitsPerSample = 32;
    waveFormat.Format.nBlockAlign = waveFormat.Format.wBitsPerSample * waveFormat.Format.nChannels / 8;
    waveFormat.Format.nAvgBytesPerSec = waveFormat.Format.nSamplesPerSec * waveFormat.Format.nBlockAlign;
    waveFormat.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    waveFormat.Samples.wValidBitsPerSample = waveFormat.Format.wBitsPerSample;
    waveFormat.dwChannelMask = (1 << channelCount) - 1;
    waveFormat.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;

    CoTaskMemFree(_pwfx);

    hr = _pAudioClient->Initialize(
            AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_LOOPBACK,
            REFTIMES_PER_SEC,
            0,
            (WAVEFORMATEX *) &waveFormat,
            nullptr);

    if (FAILED(hr)) {
        mainlog->error(L"{} WASAPIOutputLoopbackSource: pAudioClient->Initialize failed: 0x{:08X}", _pSourceDeviceId,
                       (uint32_t) hr);
        throw AppException("IsFormatSupported failed");
    }
    if (FAILED(_pAudioClient->GetBufferSize(&_bufferSize)) || !_bufferSize) {
        throw AppException("Cannot get the loopback buffer size");
    }
    _tempBuffers.resize(_channelCount);
    for (auto &channelBuffer: _tempBuffers) {
        channelBuffer.resize(blockFrames);
    }

    // Create capture clinet
    IAudioCaptureClient *pCaptureClient_ = nullptr;
    hr = _pAudioClient->GetService(
            __uuidof(IAudioCaptureClient),
            (void **) &pCaptureClient_);
    if (FAILED(hr)) {
        mainlog->error(L"{} WASAPIOutputLoopbackSource: pAudioClient->GetService failed: 0x{:08X}", _pSourceDeviceId,
                       (uint32_t) hr);
        throw AppException("GetService failed");
    }
    _pAudioCaptureClient = make_autorelease(pCaptureClient_);

    mainlog->debug(L"{} WASAPIOutputLoopbackSource resample: {} -> {}",
                  _pSourceDeviceId,
                  waveFormat.Format.nSamplesPerSec,
                  _sampleRate);
    for (int ch = 0; ch < _channelCount; ch++) {
        _audioBuffer.emplace_back((_bufferSize + 1024) * 2);
        _resamplers.push_back(
                std::make_unique<r8b::CDSPResampler24>(waveFormat.Format.nSamplesPerSec, _sampleRate,
                                                       (int) _bufferSize));
    }
    // render() takes whole blocks only, so a block the ring can't hold never plays.
    if (!canRenderBlock()) {
        mainlog->warn(L"{} WASAPIOutputLoopbackSource: the ASIO buffer of {} frames is larger than the "
                      L"capture ring of {} frames, so the loopback stays silent",
                      _pSourceDeviceId, blockFrames, _audioBuffer[0].capacity());
    }

    if (FAILED(_pAudioClient->Start())) throw AppException("Cannot start loopback capture");
    _fetchThread = std::make_unique<std::thread>(&WASAPIOutputLoopbackSource::_fetchThreadProc, this);
}

WASAPIOutputLoopbackSource::~WASAPIOutputLoopbackSource() {
    _stopFetch = true;
    _fetchThread->join();
    if (!_failed) _pAudioClient->Stop();
}

void WASAPIOutputLoopbackSource::_fetchThreadProc() {
    ZoneScoped;

    ComInitializer com;

    std::vector<double *> outputSamples(_channelCount);
    std::vector<int> outputLength(_channelCount);

    // Vector for getting audio data
    std::vector<std::vector<double>> audioInputBuffers(_channelCount);
    for (auto &channelBuffer: audioInputBuffers) {
        channelBuffer.resize(_bufferSize);
    }

    while (!_stopFetch) {
        UINT32 numFramesAvailable = 0;
        auto hr = readCapturePacket(*_pAudioCaptureClient, [&](BYTE *pData, UINT32 frames, DWORD flags) {
            numFramesAvailable = frames;
            if (audioInputBuffers[0].size() < numFramesAvailable) {
                ZoneScopedN("Buffer upgrade");
                mainlog->warn(
                        L"{} WASAPIOutputLoopbackSource::render: buffer size inadequate: tempBuffer.size({}) < numFramesAvailable({})",
                        _pSourceDeviceId, audioInputBuffers[0].size(), numFramesAvailable);
                for (auto &channelBuffer: audioInputBuffers) {
                    channelBuffer.resize(numFramesAvailable);
                }
            }

            // Fetch data
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
                ZoneScopedN("Fetch audio data - silent");
                mainlog->debug(L"{} WASAPIOutputLoopbackSource::render fetched buffer size {} [silent]",
                               _pSourceDeviceId,
                               numFramesAvailable);
                for (int ch = 0; ch < _channelCount; ch++) {
                    std::fill(audioInputBuffers[ch].data(), audioInputBuffers[ch].data() + numFramesAvailable, 0.0);
                }
            } else {
                ZoneScopedN("Fetch audio data");
                for (int ch = 0; ch < _channelCount; ch++) {
                    auto in = reinterpret_cast<int32_t *>(pData) + ch;
                    auto pStart = audioInputBuffers[ch].data();
                    auto pEnd = audioInputBuffers[ch].data() + numFramesAvailable;
                    for (auto p = pStart; p != pEnd; p++) {
                        *p = *in / 2147483648.0;
                        in += _channelCount;
                    }
                }
                mainlog->debug(L"{} WASAPIOutputLoopbackSource::render fetched buffer size {}", _pSourceDeviceId,
                               numFramesAvailable);
            }
        });
        if (hr == AUDCLNT_S_BUFFER_EMPTY) {
            Sleep(1);
            continue;
        }
        if (FAILED(hr)) {
            if (_stopFetch) return;
            _failed = true;
            _pAudioClient->Stop();
            mainlog->error(L"{} Loopback capture stopped (0x{:08X}). Reset output to retry.",
                           _pSourceDeviceId, (uint32_t) hr);
            _onFailure();
            return;
        }

        {
            ZoneScopedN("Resample & enqueue");
            UINT32 resamplerInputPos = 0;
            while (resamplerInputPos < numFramesAvailable) {
                auto packetSize = std::min(numFramesAvailable - resamplerInputPos, _bufferSize);

                // Resample outputs
                for (int ch = 0; ch < _channelCount; ch++) {
                    outputLength[ch] = _resamplers[ch]->process(
                            audioInputBuffers[ch].data() + resamplerInputPos,
                            packetSize,
                            outputSamples[ch]);
                }

                // Enqueue
                {
                    std::lock_guard guard(_audioBufferLock);
                    for (int ch = 0; ch < _channelCount; ch++) {
                        if (!_audioBuffer[ch].push(outputSamples[ch], outputLength[ch])) {
                            mainlog->debug(
                                    L"{} WASAPIOutputLoopbackSource::render: ringbuffer[{}] overflow - capacity {}, size {}, new {}",
                                    _pSourceDeviceId, ch, _audioBuffer[0].capacity(), _audioBuffer[0].size(),
                                    outputLength[ch]);
                        }
                    }
                }

                resamplerInputPos += packetSize;
            }
        }
    }
}

void WASAPIOutputLoopbackSource::render(int64_t currentFrame, std::vector<std::vector<int32_t>> *outputBuffer) {
    if (_failed) return;
    const auto outputSize = outputBuffer->at(0).size();
    if (outputSize != _tempBuffers[0].size()) return;

    {
        std::lock_guard guard(_audioBufferLock);
        // Keep channels aligned and leave the host mix untouched on underrun.
        for (const auto &channel: _audioBuffer) {
            if (channel.size() < outputSize) return;
        }
        for (unsigned ch = 0; ch < _channelCount; ch++) {
            _audioBuffer[ch].get(_tempBuffers[ch].data(), outputSize);
        }
    }

    for (size_t ch = 0; ch < _tempBuffers.size(); ch++) {
        auto &outputBufferChannel = outputBuffer->at(ch);
        for (size_t i = 0; i < outputSize; i++) {
            outputBufferChannel[i] += (int) round(_tempBuffers[ch][i] * _gain * (1 << 23));
        }
    }
}
