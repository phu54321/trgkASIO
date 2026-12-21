/*  trgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of trgkASIO.

    trgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    trgkASIO is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with trgkASIO; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/


#ifndef TRGKASIO_RUNNINGSTATE_H
#define TRGKASIO_RUNNINGSTATE_H

#include <Windows.h>
#include "AsioHost.h"
#include "pref/UserPref.h"
#include "utils/WASAPIUtils.h"
#include "MessageWindow/MessageWindow.h"
#include "MessageWindow/KeyDownListener.h"
#include "audioInputs/AudioSource.h"
#include "audioOutputs/WASAPIOutput/WASAPIOutputEvent.h"
#include "utils/SynchronizedClock.h"
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <tracy/Tracy.hpp>

class WASAPIOutputLoopbackSource;

struct StreamConfig {
    int sampleRate;
    int bufferSize;
    // Fixed for the driver's lifetime; the host sized its buffers for it.
    int channelCount;
    // Hard reset keeps it, by device ID. The other outputs come from the settings.
    IMMDevicePtr mainDevice;
};

/**
 * Driver state between ASIO start() and stop().
 *
 * Owns the audio engine: output devices (opened on construction),
 * additional sources, the tray icon, and the poll thread. The poll thread
 * pulls one buffer from the host per ASIO buffer period, mixes in the
 * additional sources and pushes the result to the outputs that have started.
 *
 * Must not outlive `host`. Destruction stops the poll thread first,
 * then releases outputs and sources.
 */
class RunningState {
public:
    /**
     * @throws AppException if an output device cannot be opened.
     */
    RunningState(const StreamConfig &config, AsioHost &host);

    ~RunningState();

    void signalOutputReady();

    /**
     * Thread-safe. The poll thread closes every output, reloads the settings
     * file and opens the outputs again. The main output reopens the same
     * device, by ID; the other targets are resolved again from the settings,
     * so changes to them take effect. The additional sources are created again
     * from the settings too, and the reset hotkey and log level are applied.
     * The channel count stays as it was.
     * Devices that can't be opened are skipped. The host stops receiving
     * bufferSwitch while this runs.
     */
    void requestHardReset();

    /**
     * Mean fill, in frames, that the poll thread holds the main output's ring
     * buffer at right before each buffer event. `takeFrames` is what the main
     * output's buffer event takes (AudioOutput::takeFrames()).
     */
    static double mainRingFillTarget(long bufferSize, long takeFrames, int sampleRate);

    /**
     * Expected frames from a bufferSwitch to the main output playing the first
     * frame the host wrote in it, once the ring buffer fill holds its target.
     * `queuedAtTake` is AudioOutput::queuedAtTake(). Excludes the hardware's
     * own latency.
     */
    static double expectedOutputLatency(long bufferSize, long takeFrames, long queuedAtTake, int sampleRate);

    struct MainOutputBackend {
        OutputBackend backend;
        // Requested WaveRT buffer size, from durationOverride or the default.
        size_t waveRTBufferFrames;
    };

    /** The backend the device uses as the main output, from its per-device settings. */
    static MainOutputBackend mainOutputBackend(const UserPref &pref, const IMMDevicePtr &device,
                                               long bufferSize, int sampleRate);

private:
    void signalStop();

    /**
     * @return null if the main output fails to open through WaveRT, after notifying the user
     * @throws AppException if the device cannot be opened otherwise.
     */
    AudioOutputPtr openOutput(int index, const IMMDevicePtr &device);

    /**
     * Resolves the targets after the first in _pref and appends them to _outputList,
     * null for those that fail to open.
     */
    void openOtherOutputs();

    /**
     * Creates the additional sources in _pref (keyboard clap, loopback input).
     * Sources that fail to start are skipped.
     */
    void openSources();

    /**
     * Shows the stream format, and the main output latency once measured,
     * in the tray tooltip.
     */
    void updateTrayTooltip(std::optional<double> latencyFrames);

    void hardReset();

    const StreamConfig _config;
    // Loaded on construction and on hard reset, with the channel count from _config.
    UserPrefPtr _pref;
    AsioHost &_host;
    std::atomic<bool> _hardResetRequested = false;

    // Clock-related variables
    SynchronizedClock _clock;
    std::mutex _clockStateLock;
    bool _isOutputReady = true;
    bool _pollStop = false;


    std::thread _pollThread;

    std::vector<std::shared_ptr<AudioSource>> _sources;
    // Also in _sources.
    std::shared_ptr<WASAPIOutputLoopbackSource> _loopbackSource;

    std::vector<AudioOutputPtr> _outputList;
    // Always _outputList[0], both possibly null after a hard reset.
    AudioOutputPtr _mainOutput;
    MessageWindow _msgWindow;
    KeyDownListener _keyListener;

    static void threadProc(RunningState *state);
};

#endif //TRGKASIO_RUNNINGSTATE_H
