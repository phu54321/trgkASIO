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

#ifndef TRGKASIO_WASAPIOUTPUTLOOPBACKSOURCE_H
#define TRGKASIO_WASAPIOUTPUTLOOPBACKSOURCE_H

#include <Audioclient.h>
#include <mutex>
#include <functional>
#include "../AudioSource.h"
#include "../../wasapi/WASAPIUtils.h"
#include "../../utils/RingBuffer.h"
#include "../../lib/r8brain_free_src/CDSPResampler.h"
#include <string>
#include <atomic>
#include <memory>
#include <thread>


class WASAPIOutputLoopbackSource : public AudioSource {
public:
    WASAPIOutputLoopbackSource(const std::shared_ptr<IMMDevice> &pSourceDevice, int channelCount, int sampleRate,
                               int blockFrames, double gain, std::function<void()> onFailure);

    ~WASAPIOutputLoopbackSource() override;

    void render(int64_t currentFrame, std::vector<std::vector<int32_t>> *outputBuffer) override;

    bool canRenderBlock() const { return _audioBuffer[0].capacity() >= _tempBuffers[0].size(); }
    bool failed() const { return _failed; }

private:
    void _fetchThreadProc();

    std::unique_ptr<std::thread> _fetchThread;
    std::atomic<bool> _stopFetch = false;
    std::atomic<bool> _failed = false;
    std::function<void()> _onFailure;
    std::wstring _pSourceDeviceId;

    std::shared_ptr<IAudioCaptureClient> _pAudioCaptureClient;
    std::shared_ptr<IAudioClient> _pAudioClient;
    std::vector<std::vector<double>> _tempBuffers;
    int _sampleRate;
    int _channelCount;
    const double _gain;
    WAVEFORMATEX *_pwfx = nullptr;
    UINT32 _bufferSize;
    std::vector<std::unique_ptr<r8b::CDSPResampler24>> _resamplers;

    std::mutex _audioBufferLock;
    std::vector<RingBuffer<double>> _audioBuffer;
};


#endif //TRGKASIO_WASAPIOUTPUTLOOPBACKSOURCE_H
