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

//
// Created by whyask37 on 2024-11-27.
//

#include <Audioclient.h>
#include "WASAPIOutputLoopbackSource.h"
#include "../../utils/logger.h"
#include "../../utils/raiiUtils.h"
#include <tracy/Tracy.hpp>
#include <algorithm>

#define REFTIMES_PER_SEC  10000000

WASAPIOutputLoopbackSource::WASAPIOutputLoopbackSource(const IMMDevicePtr &pSourceDevice,
                                                       const IMMDevicePtr &mainDevice,
                                                       int channelCount, int sampleRate, int blockFrames,
                                                       double gain,
                                                       bool interceptDefaultOutput)
        : _channelCount(channelCount), _sampleRate(sampleRate), _gain(gain), _pSourceDevice(pSourceDevice),
          _pSourceDeviceId(getDeviceId(pSourceDevice)) {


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

    mainlog->info(L"{} WASAPIOutputLoopbackSource resample: {} -> {}",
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
    if (_audioBuffer[0].capacity() < (size_t) blockFrames) {
        mainlog->warn(L"{} WASAPIOutputLoopbackSource: the ASIO buffer of {} frames is larger than the "
                      L"capture ring of {} frames, so the loopback stays silent",
                      _pSourceDeviceId, blockFrames, _audioBuffer[0].capacity());
        interceptDefaultOutput = false;
    }

    if (FAILED(_pAudioClient->Start())) throw AppException("Cannot start loopback capture");
    _fetchThread = std::make_unique<std::thread>(&WASAPIOutputLoopbackSource::_fetchThreadProc, this);
    if (interceptDefaultOutput) {
        _volumeEvent = make_autoclose(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        if (!_volumeEvent) {
            mainlog->warn("Cannot create the volume event. Skipping redirect.");
            return;
        }
        try {
            _volumeSyncThread = std::make_unique<std::thread>(
                    &WASAPIOutputLoopbackSource::_volumeSyncThreadProc, this, mainDevice);
            _redirectPending = true;
        } catch (const std::system_error &e) {
            mainlog->warn("Cannot start the redirect worker: {}", e.what());
        }
    }
}

WASAPIOutputLoopbackSource::~WASAPIOutputLoopbackSource() {
    _stopThreads = true;
    stopRedirect();
    _fetchThread->join();
    _pAudioClient->Stop();
}

void WASAPIOutputLoopbackSource::onMainOutputStarted() {
    if (!_redirectPending) return;
    _redirectPending = false;
    SetEvent(_volumeEvent.get());
}

void WASAPIOutputLoopbackSource::stopRedirect() {
    if (!_volumeSyncThread || !_volumeSyncThread->joinable()) return;
    _stopRedirect = true;
    SetEvent(_volumeEvent.get());
    _volumeSyncThread->join();
}

void WASAPIOutputLoopbackSource::_fetchThreadProc() {
    ZoneScoped;

    UINT32 numFramesAvailable;
    UINT32 packetLength = 0;
    BYTE *pData;
    DWORD flags;

    std::vector<double *> outputSamples(_channelCount);
    std::vector<int> outputLength(_channelCount);

    // Vector for getting audio data
    std::vector<std::vector<double>> audioInputBuffers(_channelCount);
    for (auto &channelBuffer: audioInputBuffers) {
        channelBuffer.resize(_bufferSize);
    }

    // Fetch all
    while (!_stopThreads) {
        _pAudioCaptureClient->GetNextPacketSize(&packetLength);
        mainlog->debug(L"{} WASAPIOutputLoopbackSource::render: GetNextPacketSize {}", _pSourceDeviceId, packetLength);
        while (packetLength != 0) {
            _pAudioCaptureClient->GetBuffer(
                    &pData,
                    &numFramesAvailable,
                    &flags, nullptr, nullptr);

            // Buffer upgrade..
            if (audioInputBuffers[0].size() < numFramesAvailable) {
                ZoneScopedN("Buffer upgrade");
                mainlog->warn(
                        L"{} WASAPIOutputLoopbackSource::render: buffer size inadequate: tempBuffer.size({}) < numFramesAvailable({})",
                        _pSourceDeviceId, audioInputBuffers.size(), numFramesAvailable);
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

            _pAudioCaptureClient->ReleaseBuffer(numFramesAvailable);
            _pAudioCaptureClient->GetNextPacketSize(&packetLength);
        }

        Sleep(1);
    }
}

void WASAPIOutputLoopbackSource::_volumeSyncThreadProc(IMMDevicePtr mainDevice) {
    // Keep endpoint activation and policy changes off the audio thread.
    if (WaitForSingleObject(_volumeEvent.get(), INFINITE) != WAIT_OBJECT_0 || _stopRedirect) return;
    ComInitializer com;
    if (!com.initialized()) {
        mainlog->warn("Cannot initialize COM. Skipping redirect.");
        return;
    }
    auto previousId = getDeviceId(getDefaultOutputDevice());
    if (previousId.empty() || _pSourceDeviceId.empty()) {
        mainlog->warn("Cannot identify the Windows default or loopback output. Skipping redirect.");
        return;
    }
    VolumeRAII main(mainDevice);
    VolumeRAII source(_pSourceDevice);
    bool mainMuted;
    float mainVolume;
    if (!main.get(&mainMuted, &mainVolume) || !source.setMute(true)) {
        mainlog->warn("Cannot prepare loopback volume. Skipping redirect.");
        return;
    }
    if (!source.setVolume(mainMuted ? 0.0f : mainVolume)) return;
    if (_stopRedirect) return;
    if (!setDefaultOutputDeviceId(_pSourceDeviceId)) {
        mainlog->warn("Cannot redirect the Windows default output.");
        return;
    }
    _previousDefault = std::move(previousId);
    source.notifyChanges(_volumeEvent);
    float prevVolume = -1e9;

    while (!_stopRedirect) {
        bool muted;
        float volume;
        if (source.get(&muted, &volume)) {
            // The mute and volume keys unmute it, which would play the sound twice.
            if (!muted) source.setMute(true);
            if (volume != prevVolume) {
                main.setVolume(volume);
                prevVolume = volume;
            }
        }
        // Also check every 10ms, in case a notification doesn't come.
        WaitForSingleObject(_volumeEvent.get(), 10);
    }
    if (!setDefaultOutputDeviceId(*_previousDefault)) {
        mainlog->warn("Cannot restore the Windows default output.");
    }
}

void WASAPIOutputLoopbackSource::render(int64_t currentFrame, std::vector<std::vector<int32_t>> *outputBuffer) {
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
