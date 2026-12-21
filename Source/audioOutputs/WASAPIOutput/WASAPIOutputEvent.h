// Copyright (C) 2023 Hyun Woo Park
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

#include "../AudioOutput.h"
#include "tracy/Tracy.hpp"
#include "../OutputRing.h"
#include "createOutputIAudioClient.h"
#include "../../utils/SynchronizedClock.h"

class WASAPIOutputEvent : public AudioOutput {
public:
    WASAPIOutputEvent(
            const std::shared_ptr<IMMDevice> &pDevice,
            const UserPrefPtr &pref,
            int sampleRate,
            UINT32 inputBufferSize,
            WASAPIMode mode,
            int ringBufferSizeMultiplier,
            SynchronizedClock &clock);

    ~WASAPIOutputEvent();

    void pushSamples(const std::vector<std::vector<int32_t>> &buffer,
                     double hostTime) override;

    bool started() override { return _started; }

    const wchar_t *backendName() const override { return L"WASAPI"; }

    // Each buffer event takes and then holds one whole buffer.
    size_t deviceBufferFrames() const override { return _outputBufferSize; }
    size_t takeFrames() const override { return _outputBufferSize; }
    size_t queuedAtTake() const override { return _outputBufferSize; }

    int64_t playedSampleCount() const override { return _playedSampleCount; }

    // Latency is measured in exclusive mode only.
    std::optional<OutputRing::BufferedBeforeLoad> takeBufferedBeforeLoad() override {
        return _ring->takeBufferedBeforeLoad();
    }

    /**
     * Measured from the device play position since shortly after the stream
     * started. Returns std::nullopt until enough time has passed, or in shared
     * mode.
     */
    std::optional<double> deviceRatePpm() override;

private:
    void start();

    void stop();

    std::atomic<bool> _started = false;

    static DWORD WINAPI playThread(LPVOID pThis);

private:
    HRESULT LoadData(const std::shared_ptr<IAudioRenderClient> &pRenderClient,
                     IAudioClock *pAudioClock);

private:
    UINT32 _inputBufferSize;
    UINT32 _outputBufferSize;
    std::atomic<int64_t> _playedSampleCount;

    WASAPIMode _mode;

    std::shared_ptr<IMMDevice> _pDevice;
    std::shared_ptr<IAudioClient> _pAudioClient;
    std::wstring _pDeviceId;
    WAVEFORMATEXTENSIBLE _waveFormat{};

    std::unique_ptr<OutputRing> _ring;
    // Frames handed to the endpoint so far. Play thread only.
    uint64_t _framesReleased = 0;
    UINT64 _clockFrequency = 0;

    struct ClockSample {
        double time;    // seconds, system clock
        double frames;  // device play position
    };
    std::mutex _clockMutex;
    // Guarded by _clockMutex.
    std::optional<ClockSample> _clockFirst;
    std::optional<ClockSample> _clockAnchor;
    ClockSample _clockLatest{};

    HANDLE _stopEvent = nullptr;
    std::thread _playThread;

    SynchronizedClock &_clock;
};

#endif //TRGKASIO_WASAPIOUTPUTEVENT_H
