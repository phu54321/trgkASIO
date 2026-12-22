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

#ifndef TRGKASIO_WASAPIOUTPUTLOOPBACKSOURCE_H
#define TRGKASIO_WASAPIOUTPUTLOOPBACKSOURCE_H

#include <optional>
#include "../AudioSource.h"
#include "../../utils/WASAPIUtils.h"
#include "../../utils/RingBuffer.h"
#include "../../lib/r8brain_free_src/CDSPResampler.h"
#include "../../utils/volumeRAII.h"
#include <string>
#include <atomic>
#include <memory>
#include <thread>


class WASAPIOutputLoopbackSource : public AudioSource {
public:
    /**
     * @param mainDevice plays what this source captures
     * @param gain amplitude factor for the captured sound
     * @param interceptDefaultOutput makes the loopback device the Windows default
     *     output, and the volume of `mainDevice` follow its volume
     */
    WASAPIOutputLoopbackSource(const IMMDevicePtr &pSourceDevice, const IMMDevicePtr &mainDevice,
                               int channelCount, int sampleRate, int blockFrames, double gain,
                               bool interceptDefaultOutput);

    ~WASAPIOutputLoopbackSource() override;

    void render(int64_t currentFrame, std::vector<std::vector<int32_t>> *outputBuffer) override;

    void onMainOutputStarted();
    void stopRedirect();
    // Read after stopRedirect() joins the worker, when resolving extra outputs.
    std::optional<std::wstring> redirectedDefaultDeviceId() const { return _previousDefault; }

private:
    void _fetchThreadProc();

    /** Keeps the loopback device muted and copies its volume to the main output. */
    void _volumeSyncThreadProc(IMMDevicePtr mainDevice);

    std::unique_ptr<std::thread> _fetchThread;
    std::unique_ptr<std::thread> _volumeSyncThread;
    std::atomic<bool> _stopThreads = false;

    IMMDevicePtr _pSourceDevice;
    std::wstring _pSourceDeviceId;

    std::optional<std::wstring> _previousDefault;
    bool _redirectPending = false;
    std::atomic<bool> _stopRedirect = false;
    // Wakes _volumeSyncThread when the loopback device's volume or mute changes, and to stop.
    std::shared_ptr<void> _volumeEvent;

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
