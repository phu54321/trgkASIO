// Copyright (C) 2026 Hyunwoo Park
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

#ifndef TRGKASIO_WAVERTOUTPUT_H
#define TRGKASIO_WAVERTOUTPUT_H

#include "WaveRTCursor.h"
#include "WaveRTPin.h"
#include <mmdeviceapi.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "../AudioOutput.h"
#include "../OutputRing.h"
#include "../../pref/UserPref.h"
#include "../../utils/SynchronizedClock.h"

/**
 * Exclusive output through a WaveRT pin, with notifications at the middle and
 * end of the cyclic buffer. Each notification fills the half that just played,
 * alternating halves, so the buffer is always one half ahead. A whole buffer
 * without a notification means one was missed, and the pin starts over.
 *
 * Normally a play thread fills each half from the ring buffer.
 *
 * In direct mode the buffer is twice the ASIO buffer, the notifications drive
 * the host's callbacks through hostClockEvent(), and pushSamples() writes each
 * block straight into the half that just played.
 */
class WaveRTOutput : public AudioOutput {
public:
    /**
     * @param bufferFrames requested cyclic buffer size; the driver may adjust
     *        it, except in direct mode, where it must be 2 * inputBufferSize
     * @throws AppException if the device can't be opened through WaveRT
     */
    WaveRTOutput(const std::shared_ptr<IMMDevice> &pDevice,
                 const UserPrefPtr &pref,
                 int sampleRate,
                 UINT32 inputBufferSize,
                 size_t bufferFrames,
                 bool direct,
                 SynchronizedClock &clock);

    ~WaveRTOutput() override;

    void pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) override;

    bool started() override { return _started; }

    const wchar_t *backendName() const override { return _direct ? L"WaveRT direct" : L"WaveRT"; }

    size_t deviceBufferFrames() const override { return _bufferFrames; }

    // Notifications come every half buffer, each taking what played since the last one.
    size_t takeFrames() const override { return _bufferFrames / 2; }
    size_t queuedAtTake() const override { return _bufferFrames / 2; }

    int64_t playedSampleCount() const override { return _playedSampleCount; }

    std::optional<OutputRing::BufferedBeforeLoad> takeBufferedBeforeLoad() override {
        return _ring->takeBufferedBeforeLoad();
    }

    /**
     * Measured from the device position, which may only move in steps of
     * about a millisecond, so it takes longer than WASAPI's to settle.
     */
    std::optional<double> deviceRatePpm() override;

    HANDLE hostClockEvent() override { return _direct ? _pin.notificationEvent() : nullptr; }

    bool hostClockTick() override;

private:
    // Opens the first render pin that can be opened and allocates its buffer.
    void openPin();
    void allocateBuffer();
    void playThread();
    void writeSilence(uint64_t start, uint64_t frames);
    // Prefills silence and runs the pin.
    void startStream();
    // Opens the pin afresh after the halves got out of step.
    void restartStream();
    /** Returns false if the stream restarted instead, or failed to. */
    bool onNotification();
    // Fills the half that just played from the ring buffer, or with silence.
    void fillHalf();

    const bool _direct;
    const UserPrefPtr _pref;
    const size_t _requestedBufferFrames;
    // Used by the thread that handles notifications: the play thread, or the
    // poll thread in direct mode.
    std::unique_ptr<WaveRTCursor> _cursor;
    double _lastNotificationTime = 0;

    std::wstring _deviceId;
    std::shared_ptr<IMMDevice> _pDevice;
    UINT32 _inputBufferSize;
    WAVEFORMATEXTENSIBLE _waveFormat{};
    WaveRTPin _pin;
    size_t _bufferFrames = 0;
    std::unique_ptr<OutputRing> _ring;
    std::atomic<int64_t> _playedSampleCount = 0;
    std::atomic<bool> _started = false;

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

#endif //TRGKASIO_WAVERTOUTPUT_H
