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

#ifndef TRGKASIO_WDMKSOUTPUT_H
#define TRGKASIO_WDMKSOUTPUT_H

#include "KsHalfStream.h"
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
 * Exclusive output through kernel streaming, buffered as two halves (see
 * KsHalfStream). Each time a half has played, it is refilled and submitted,
 * alternating halves, so the device always holds one half ahead. When one
 * event stands for both halves, a whole buffer without one means one was
 * missed and the halves are out of step, so the pin starts over.
 *
 * Normally a play thread fills each half from the ring buffer.
 *
 * In direct mode each half is one ASIO buffer, the device events drive the
 * host's callbacks through hostClockEvent(), and pushSamples() writes each
 * block straight into the half that just played. As the poll thread handles
 * the events, the output stops and asks to be reopened (needsReopen())
 * instead of starting the pin over itself.
 */
class WdmKsOutput : public AudioOutput {
public:
    /**
     * Asks for requestedBufferFrames(), which the driver may adjust, except in direct mode.
     * @throws AppException if the device can't be opened through kernel streaming
     */
    WdmKsOutput(const std::shared_ptr<IMMDevice> &pDevice,
                const UserPrefPtr &pref,
                int sampleRate,
                UINT32 inputBufferSize,
                bool direct,
                SynchronizedClock &clock);

    /**
     * Size of both halves together that the device's settings ask for: its
     * durationOverride, or a default without one. Twice the ASIO buffer in direct mode.
     */
    static size_t requestedBufferFrames(const UserPref &pref, const std::shared_ptr<IMMDevice> &pDevice,
                                        UINT32 inputBufferSize, int sampleRate, bool direct);

    ~WdmKsOutput() override;

    void pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) override;

    bool started() override { return _started; }

    const wchar_t *backendName() const override { return _backendName.c_str(); }

    size_t deviceBufferFrames() const override { return 2 * _halfFrames; }

    // Each event takes the half that just played, with the other still to play.
    size_t takeFrames() const override { return _halfFrames; }
    size_t queuedAtTake() const override { return _halfFrames; }

    int64_t playedSampleCount() const override { return _playedSampleCount; }

    std::optional<OutputRing::BufferedBeforeLoad> takeBufferedBeforeLoad() override {
        return _ring->takeBufferedBeforeLoad();
    }

    /**
     * Measured from the count of halves played against the time of their
     * events, so it takes about a minute to settle past the events' jitter.
     */
    std::optional<double> deviceRatePpm() override;

    HANDLE hostClockEvent() override { return _direct && _started ? _stream->playedEvent(_next) : nullptr; }

    bool hostClockTick() override;

    bool needsReopen() const override { return _reopenRequested; }

private:
    // Opens the first render pin that can be opened.
    void openStream();
    // Prefills both halves with silence and starts the stream.
    void startStream();
    // Opens the pin afresh after the halves got out of step.
    void restartStream();
    // Starts the pin over, or in direct mode stops and asks to be reopened.
    void recover();
    /** Returns false if the stream restarted instead, or failed to. */
    bool onPlayed();
    // Fills the half that just played from the ring buffer, or with silence.
    void fillHalf();
    void playThread();

    const bool _direct;
    const UserPrefPtr _pref;
    const size_t _requestedBufferFrames;
    std::wstring _deviceId;
    std::shared_ptr<IMMDevice> _pDevice;
    UINT32 _inputBufferSize;
    WAVEFORMATEXTENSIBLE _waveFormat{};
    std::wstring _backendName;

    std::unique_ptr<KsHalfStream> _stream;
    size_t _halfFrames = 0;
    // Used by the thread that handles the events: the play thread, or the poll
    // thread in direct mode.
    int _next = 0;
    uint64_t _halvesPlayed = 0;
    // Direct mode: an event came since the last block, so the half it played is free.
    bool _halfPlayed = false;
    double _lastPlayedTime = 0;

    std::unique_ptr<OutputRing> _ring;
    std::atomic<int64_t> _playedSampleCount = 0;
    std::atomic<bool> _started = false;
    std::atomic<bool> _reopenRequested = false;

    struct ClockSample {
        double time;    // seconds, system clock
        double frames;  // frames played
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

#endif //TRGKASIO_WDMKSOUTPUT_H
