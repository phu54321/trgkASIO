/*  trgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of trgkASIO.

    trgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3 of the License, or
    (at your option) any later version.

    trgkASIO is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with trgkASIO; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/


#ifndef TRGKASIO_PREPAREDSTATE_H
#define TRGKASIO_PREPAREDSTATE_H

#include <memory>
#include <mutex>
#include <vector>
#include "asiosys.h"
#include "asio.h"
#include "audioOutputs/AudioOutput.h"
#include "devices/AudioDevices.h"
#include "asio/TrgkASIOImpl.h"
#include "AsioHost.h"

class RunningState;

/**
 * Driver state between ASIO createBuffers() and disposeBuffers().
 *
 * Owns the host side of the driver: the ASIO double buffers whose pointers
 * are handed to the host, the host callbacks, and the sample position.
 * These stay valid across repeated start() / stop().
 *
 * start() creates a RunningState and stop() destroys it.
 * At most one RunningState exists at a time.
 */
class PreparedState : public AsioHost {
public:
    PreparedState(
            MainOutputDevice &mainDevice,
            int sampleRate,
            int bufferSize,
            int channelCount,
            ASIOCallbacks *callbacks
    );

    ~PreparedState();

    void InitASIOBufferInfo(ASIOBufferInfo *infos, int infoCount);

    bool start();

    bool stop();

public:
    void outputReady();

    /** @return false if the stream isn't running */
    bool openSettings();

    bool canRequestReset() const;

    void requestReset();

    double readBuffer(std::vector<std::vector<int32_t>> &out) override;

    void switchBuffer() override;

    ASIOError getSamplePosition(ASIOSamples *sPos, ASIOTimeStamp *tStamp) const;

    /**
     * Whether the host requested this channel in createBuffers.
     */
    bool isChannelActive(int channel) const;

private:
    void bufferSwitch(long doubleBufferIndex, ASIOBool directProcess);

    const int _bufferSize;
    const int _sampleRate;
    const int _channelCount;
    ASIOCallbacks *_callbacks;
    MainOutputDevice &_mainDevice;

    // The half handed to the host in the latest bufferSwitch.
    int _bufferIndex = 0;
    std::vector<std::vector<int32_t>> _buffers[2];
    std::vector<bool> _activeChannels;

    mutable std::mutex _positionLock;
    ASIOTimeStamp _theSystemTime = {0, 0};
    // accurateTime() of the latest bufferSwitch. Poll thread only, once started.
    double _lastSwitchTime = 0;
    uint64_t _samplePosition = 0;
    std::mutex _runningLock;
    std::unique_ptr<RunningState> _runningState;

};


#endif //TRGKASIO_PREPAREDSTATE_H
