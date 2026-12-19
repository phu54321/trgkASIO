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
#include <chrono>
#include <optional>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <tracy/Tracy.hpp>

struct StreamConfig {
    int sampleRate;
    int bufferSize;
    UserPrefPtr pref;
    std::vector<IMMDevicePtr> deviceList;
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
     * Thread-safe. Restarts the stream of every output on its current device.
     */
    void requestReset();

    /**
     * Thread-safe. The poll thread closes every output, reloads the settings
     * file, resolves the output devices again and opens them, so changes to
     * the default device or the output list take effect. The channel count
     * stays as it was. Devices that can't be opened are skipped. The host
     * stops receiving bufferSwitch while this runs.
     */
    void requestHardReset();

private:
    void signalStop();

    /**
     * @throws AppException if the device cannot be opened.
     */
    std::shared_ptr<WASAPIOutputEvent> openOutput(int index, const IMMDevicePtr &device, const UserPrefPtr &pref);

    void hardReset();

    /**
     * Called on the message window thread. A press within 2 seconds of a
     * light reset escalates to a hard reset.
     */
    void onResetHotkey();

    const StreamConfig _config;
    AsioHost &_host;
    std::atomic<bool> _resetRequested = false;
    std::atomic<bool> _hardResetRequested = false;
    std::optional<std::chrono::steady_clock::time_point> _lastResetHotkeyTime;

    // Clock-related variables
    SynchronizedClock _clock;
    std::mutex _clockStateLock;
    bool _isOutputReady = true;
    bool _pollStop = false;


    std::thread _pollThread;

    std::vector<std::shared_ptr<AudioSource>> _sources;

    std::shared_ptr<WASAPIOutputEvent> _mainOutput;
    std::vector<AudioOutputPtr> _outputList;
    MessageWindow _msgWindow;
    KeyDownListener _keyListener;

    static void threadProc(RunningState *state);
};

#endif //TRGKASIO_RUNNINGSTATE_H
