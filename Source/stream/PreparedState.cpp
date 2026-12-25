/*  TrgkASIO Universal ASIO Driver

    Copyright (C) 2017 Lev Minkovsky
    Copyright (C) 2023 Hyunwoo Park (phu54321@naver.com) - modifications

    This file is part of TrgkASIO.

    TrgkASIO is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3 of the License, or
    (at your option) any later version.

    TrgkASIO is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with TrgkASIO; if not, write to the Free Software
    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/


#include "PreparedState.h"
#include "RunningState.h"
#include "devices/AudioDevices.h"
#include "logging/logger.h"
#include <spdlog/spdlog.h>

static const uint64_t twoRaisedTo32 = UINT64_C(4294967296);

ASIOError PreparedState::getSamplePosition(ASIOSamples *sPos, ASIOTimeStamp *tStamp) const {
    std::lock_guard lock(_positionLock);
    if (tStamp) {
        tStamp->lo = _theSystemTime.lo;
        tStamp->hi = _theSystemTime.hi;
    }
    if (sPos) {
        if (_samplePosition >= twoRaisedTo32) {
            sPos->hi = (unsigned long) (_samplePosition / twoRaisedTo32);
            sPos->lo = (unsigned long) (_samplePosition - (sPos->hi * twoRaisedTo32));
        } else {
            sPos->hi = 0;
            sPos->lo = (unsigned long) _samplePosition;
        }
    }
    return ASE_OK;
}

PreparedState::PreparedState(
        MainOutputDevice &mainDevice,
        int sampleRate,
        int bufferSize,
        int channelCount,
        ASIOCallbacks *callbacks
) : _callbacks(callbacks), _bufferSize(bufferSize), _sampleRate(sampleRate), _channelCount(channelCount),
    _mainDevice(mainDevice) {
    _buffers[0].resize(_channelCount);
    _buffers[1].resize(_channelCount);
    for (int i = 0; i < _channelCount; i++) {
        _buffers[0][i].assign(bufferSize, 0);
        _buffers[1][i].assign(bufferSize, 0);
    }
}

PreparedState::~PreparedState() = default;

void PreparedState::InitASIOBufferInfo(ASIOBufferInfo *bufferInfos, int infoCount) {
    _activeChannels.assign(_channelCount, false);
    for (int i = 0; i < infoCount; i++) {
        ASIOBufferInfo &info = bufferInfos[i];
        info.buffers[0] = _buffers[0].at(info.channelNum).data();
        info.buffers[1] = _buffers[1].at(info.channelNum).data();
        _activeChannels.at(info.channelNum) = true;
    }
}

bool PreparedState::isChannelActive(int channel) const {
    return 0 <= channel && channel < (int) _activeChannels.size() && _activeChannels[channel];
}

bool PreparedState::start() {
    mainlog->debug("PreparedState::start");
    if (_runningState) return true; // we are already playing

    // make sure the previous play thread exited
    {
        std::lock_guard lock(_positionLock);
        _samplePosition = 0;
    }
    _bufferIndex = 0;
    // The silent half read before the first bufferSwitch.
    _lastSwitchTime = accurateTime();
    try {
        StreamConfig config{_sampleRate, _bufferSize, _channelCount, _mainDevice};
        auto running = std::make_unique<RunningState>(config, *this);
        std::lock_guard lock(_runningLock);
        _runningState = std::move(running);
        _runningState->start();
    } catch (const std::exception &e) {
        stop();
        mainlog->error("Cannot create runningState: {}", e.what());
        return false;
    }
    return true;
}

bool PreparedState::stop() {
    mainlog->debug("PreparedState::stop");
    // Join outside the lock so an in-flight outputReady can finish.
    std::unique_ptr<RunningState> running;
    {
        std::lock_guard lock(_runningLock);
        running = std::move(_runningState);
    }
    return true;
}

void PreparedState::outputReady() {
    std::lock_guard lock(_runningLock);
    if (_runningState) _runningState->signalOutputReady();
}

bool PreparedState::openSettings() {
    std::lock_guard lock(_runningLock);
    if (!_runningState) return false;
    _runningState->openSettings();
    return true;
}

bool PreparedState::canRequestReset() const {
    return _callbacks->asioMessage != nullptr;
}

void PreparedState::requestReset() {
    _callbacks->asioMessage(kAsioResetRequest, 0, nullptr, nullptr);
}

static void toNanoSeconds(double seconds, ASIOTimeStamp *ts) {
    double nanoSeconds = seconds * 1'000'000'000.;
    const double twoRaisedTo32 = 4294967296.;
    ts->hi = (unsigned long) (nanoSeconds / twoRaisedTo32);
    ts->lo = (unsigned long) (nanoSeconds - (ts->hi * twoRaisedTo32));
}

void PreparedState::bufferSwitch(long doubleBufferIndex, ASIOBool directProcess) {
    _lastSwitchTime = accurateTime();
    {
        std::lock_guard lock(_positionLock);
        toNanoSeconds(_lastSwitchTime, &_theSystemTime);
    }
    // Not under _positionLock: hosts may call getSamplePosition from this callback.
    _callbacks->bufferSwitch(doubleBufferIndex, directProcess);
}

double PreparedState::readBuffer(std::vector<std::vector<int32_t>> &out) {
    mainlog->trace("[PreparedState::readBuffer] Reading buffer {}", _bufferIndex);
    out = _buffers[_bufferIndex];
    return _lastSwitchTime;
}

void PreparedState::switchBuffer() {
    int nextIndex = 1 - _bufferIndex;
    mainlog->trace("[PreparedState::switchBuffer] Switching to buffer {}", nextIndex);
    bufferSwitch(nextIndex, ASIOTrue);
    _bufferIndex = nextIndex;

    std::lock_guard lock(_positionLock);
    _samplePosition += _bufferSize;
}
