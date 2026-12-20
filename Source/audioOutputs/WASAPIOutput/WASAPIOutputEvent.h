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
#include "../../utils/RingBuffer.h"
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

    UINT32 getOutputBufferSize() const { return _outputBufferSize; }

    /**
     * Check how many 'real' samples were pushed to the WASAPI output sink.
     */
    int64_t playedSampleCount() const { return _playedSampleCount; }

    struct BufferedBeforeLoad {
        size_t min;
        double mean;
        // Frames from the host's timestamp for a frame to the device playing
        // it, taken for the next frame at each buffer event that took frames.
        // The mean smooths out when the host's callbacks ran. Excludes the
        // hardware's own latency. Exclusive mode only.
        std::optional<double> latencyMean;
        std::optional<double> latencyMax;
    };

    /**
     * Ring buffer fill and latency seen right before each buffer event took its
     * frames, since the previous call. Returns std::nullopt if no event came.
     * Thread-safe.
     */
    std::optional<BufferedBeforeLoad> takeBufferedBeforeLoad();

    /**
     * Device clock rate relative to the system clock, in ppm, measured from the
     * device play position since shortly after the stream started. Positive
     * means the device plays faster than its nominal rate. Returns std::nullopt
     * until enough time has passed, or in shared mode. Thread-safe.
     */
    std::optional<double> deviceRatePpm();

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

    std::vector<RingBuffer<int32_t>> _ringBufferList;
    std::mutex _ringBufferMutex;
    // Guarded by _ringBufferMutex.
    size_t _bufferedBeforeLoadMin = SIZE_MAX;
    uint64_t _bufferedBeforeLoadSum = 0;
    size_t _bufferedBeforeLoadCount = 0;
    double _latencySum = 0;
    double _latencyMax = 0;
    size_t _latencyCount = 0;
    struct PushedBlock {
        int64_t start;    // index among the frames pushed so far
        double hostTime;  // host timestamp of its first frame
    };
    // Blocks still in the ring buffer, oldest first.
    std::deque<PushedBlock> _pushedBlocks;
    int64_t _framesPushed = 0;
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
    std::vector<int32_t> _loadDataBuffer;

    HANDLE _stopEvent = nullptr;
    std::thread _playThread;

    SynchronizedClock &_clock;
};

#endif //TRGKASIO_WASAPIOUTPUTEVENT_H
