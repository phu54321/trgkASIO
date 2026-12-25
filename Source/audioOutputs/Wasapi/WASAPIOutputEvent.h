// Copyright (C) 2023 Hyun Woo Park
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



#ifndef TRGKASIO_WASAPIOUTPUTEVENT_H
#define TRGKASIO_WASAPIOUTPUTEVENT_H

#include <Windows.h>
#include <mmdeviceapi.h>
#include <Audioclient.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <optional>
#include <memory>
#include <vector>
#include <functional>
#include <thread>

#include "audioOutputs/AudioOutput.h"
#include "tracy/Tracy.hpp"
#include "audioOutputs/OutputRing.h"
#include "createOutputIAudioClient.h"
#include "utils/SynchronizedClock.h"
#include "devices/VolumeRAII.h"

class WASAPIOutputEvent : public AudioOutput {
public:
    /**
     * @param muted mutes the device until this output closes
     * @param onFailure called on the play thread if the output stops by itself
     */
    WASAPIOutputEvent(
            const std::shared_ptr<IMMDevice> &pDevice,
            const UserPrefSnapshot &pref,
            int sampleRate,
            UINT32 inputBufferSize,
            int ringBufferSizeMultiplier,
            bool muted,
            SynchronizedClock &clock,
            std::function<void()> onFailure);

    ~WASAPIOutputEvent();

    void pushSamples(const std::vector<std::vector<int32_t>> &buffer,
                     double hostTime) override;

    bool started() override { return _started; }

    const wchar_t *backendName() const override { return L"WASAPI"; }

    size_t deviceBufferFrames() const override { return _outputBufferSize; }

    int64_t playedSampleCount() const override { return _playedSampleCount; }

    // Without latency, which isn't measured in shared mode.
    std::optional<OutputRing::BufferedBeforeLoad> takeBufferedBeforeLoad() override {
        return _ring->takeBufferedBeforeLoad();
    }

private:
    void start();

    void stop();

    std::atomic<bool> _started = false;

    static DWORD WINAPI playThread(LPVOID pThis);

private:
    HRESULT LoadData(const std::shared_ptr<IAudioRenderClient> &pRenderClient);

private:
    UINT32 _inputBufferSize;
    UINT32 _outputBufferSize;
    std::atomic<int64_t> _playedSampleCount;

    std::shared_ptr<IMMDevice> _pDevice;
    // Before _pAudioClient, so the stream is gone when it unmutes the device.
    std::unique_ptr<VolumeRAII> _mute;
    std::shared_ptr<IAudioClient> _pAudioClient;
    std::wstring _pDeviceId;
    WAVEFORMATEXTENSIBLE _waveFormat{};

    std::unique_ptr<OutputRing> _ring;

    HANDLE _stopEvent = nullptr;
    std::thread _playThread;

    SynchronizedClock &_clock;
    std::function<void()> _onFailure;
};

#endif //TRGKASIO_WASAPIOUTPUTEVENT_H
