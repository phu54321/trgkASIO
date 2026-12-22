// Copyright (C) 2023 Hyunwoo Park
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
//

#include <cstring>
#include <Windows.h>
#include <spdlog/spdlog.h>
#include "TrgkASIOImpl.h"
#include "res/resource.h"
#include "utils/json.hpp"
#include "audioOutputs/WASAPIOutput/createOutputIAudioClient.h"
#include "utils/raiiUtils.h"
#include "RunningState.h"
#include "PreparedState.h"
#include "utils/logger.h"
#include "utils/hexdump.h"
#include <tracy/Tracy.hpp>


using json = nlohmann::json;

static const ASIOSampleType sampleType = ASIOSTInt32LSB;

TrgkASIOImpl::TrgkASIOImpl(void *sysRef) {
    ZoneScoped;

    auto pref = loadUserPref();
    mainlog->set_level(pref->logLevel);
    mainlog->info("Starting trgkASIOImpl...");

    // Missing targets are skipped by the resolver. Never open an extra output
    // (possibly muted for recording) as the exclusive main output.
    if (pref->deviceIdList.empty()) throw AppException("No main output configured.");
    auto devices = resolveOutputDevices({pref->deviceIdList.front()}, getDeviceId(getDefaultOutputDevice()));
    if (devices.empty()) {
        throw AppException("Main output not found. Connect it or choose another in trgkASIO Configurator.");
    }
    _mainDevice = devices[0];
    _channelCount = pref->channelCount;
}

TrgkASIOImpl::~TrgkASIOImpl() {
    ZoneScoped;

    mainlog->info("Stopping trgkASIO...");
    mainlog->flush();

    stop();
    disposeBuffers();
}



/////

ASIOError TrgkASIOImpl::getChannels(long *numInputChannels, long *numOutputChannels) {
    ZoneScoped;

    if (numInputChannels) *numInputChannels = 0;
    if (numOutputChannels) *numOutputChannels = _channelCount;
    return ASE_OK;
}

ASIOError TrgkASIOImpl::getSampleRate(ASIOSampleRate *sampleRate) {
    ZoneScoped;

    if (!sampleRate) return ASE_InvalidParameter;
    *sampleRate = _sampleRate;
    return ASE_OK;
}

UserPrefSnapshot TrgkASIOImpl::loadPrefForMainOutput() const {
    UserPrefPtr pref;
    try {
        pref = loadUserPref();
    } catch (AppException &e) {
        mainlog->error("Cannot load settings: {}. Using the defaults.", e.what());
        pref = std::make_shared<UserPref>();
    }
    pref->channelCount = _channelCount;
    return pref;
}

ASIOError TrgkASIOImpl::canSampleRate(ASIOSampleRate _sampleRate) {
    ZoneScoped;

    // Only the main output decides the sample rate. Other outputs that don't support it
    // are skipped when they are opened. Whether the main output opens at the buffer size
    // is only known when it is opened.
    int sampleRate = static_cast<int>(_sampleRate);
    if (!FindExclusiveFormat(_mainDevice, loadPrefForMainOutput(), sampleRate))
        return ASE_NoClock;
    return ASE_OK;
}

ASIOError TrgkASIOImpl::setSampleRate(ASIOSampleRate sampleRate) {
    ZoneScoped;

    mainlog->debug("setSampleRate: {} ( {} )", sampleRate, hexdump(&sampleRate, sizeof(sampleRate)));
    if (sampleRate == _sampleRate) return ASE_OK;

    auto err = canSampleRate(sampleRate);
    if (err != ASE_OK) {
        mainlog->debug(L"canSampleRate: {} (error)", err);
        return err;
    }

    _sampleRate = (int) sampleRate;

    if (_preparedState) {
        _preparedState->requestReset();
    }

    return ASE_OK;
}

///////////////

// all buffer sizes are in frames

static const char *knownChannelNames[] =
        {
                "Front left",
                "Front right",
                "Front center",
                "Low frequency",
                "Back left",
                "Back right",
                "Front left of center",
                "Front right of center",
                "Back center",
                "Side left",
                "Side right",
        };

ASIOError TrgkASIOImpl::getChannelInfo(ASIOChannelInfo *info) {
    ZoneScoped;

    if (info->isInput) return ASE_InvalidParameter;
    if (info->channel < 0 || info->channel >= _channelCount) return ASE_InvalidParameter;

    info->type = sampleType;
    info->channelGroup = 0;
    info->isActive = (_preparedState && _preparedState->isChannelActive(info->channel)) ? ASIOTrue : ASIOFalse;

    strcpy_s(info->name,
             (info->channel < sizeof(knownChannelNames) / sizeof(knownChannelNames[0]))
             ? knownChannelNames[info->channel]
             : "Unknown");

    return ASE_OK;
}

ASIOError TrgkASIOImpl::createBuffers(
        ASIOBufferInfo *bufferInfos,
        long numChannels,
        long bufferSize,
        ASIOCallbacks *callbacks) {

    ZoneScoped;

    mainlog->debug("createBuffers: numChannels {}, bufferSize {}", numChannels, bufferSize);

    // Check parameters
    if (!callbacks) return ASE_InvalidParameter;
    if (numChannels < 0 || numChannels > _channelCount) return ASE_InvalidParameter;
    for (int i = 0; i < numChannels; i++) {
        ASIOBufferInfo &info = bufferInfos[i];
        if (info.isInput || info.channelNum < 0 || info.channelNum >= _channelCount)
            return ASE_InvalidMode;
    }

    // dispose exiting buffers
    disposeBuffers();

    // Allocate!
    _bufferSize = bufferSize;
    auto prepared = std::make_unique<PreparedState>(_mainDevice, _sampleRate, _bufferSize, _channelCount,
                                                    callbacks);
    prepared->InitASIOBufferInfo(bufferInfos, numChannels);
    std::lock_guard lock(_bufferLock);
    _preparedState = std::move(prepared);
    _predictedOutputLatency = predictOutputLatency();

    return ASE_OK;
}

long TrgkASIOImpl::predictOutputLatency() const {
    // The main output writes each block into the half of its buffer that just
    // played as soon as the host signals outputReady, and it plays after the other half.
    mainlog->info("Predicted output latency {} frames", _bufferSize);
    return _bufferSize;
}

ASIOError TrgkASIOImpl::disposeBuffers() {
    ZoneScoped;
    stop();

    // Stop joins the poll thread before we take the callback lock.
    std::lock_guard lock(_bufferLock);
    _preparedState = nullptr;
    return ASE_OK;
}



////////////

ASIOError TrgkASIOImpl::start() {
    ZoneScoped;

    if (!_preparedState) return ASE_NotPresent;
    return _preparedState->start() ? ASE_OK : ASE_HWMalfunction;
}

ASIOError TrgkASIOImpl::outputReady() {
    ZoneScoped;
    std::lock_guard lock(_bufferLock);
    if (_preparedState) {
        _preparedState->outputReady();
    }
    return ASE_OK;
}

bool TrgkASIOImpl::openSettings() {
    ZoneScoped;
    std::lock_guard lock(_bufferLock);
    return _preparedState && _preparedState->openSettings();
}


ASIOError TrgkASIOImpl::stop() {
    ZoneScoped;

    if (_preparedState) {
        _preparedState->stop();
    }
    return ASE_OK;
}


////////
// auxillary functions


ASIOError TrgkASIOImpl::getSamplePosition(ASIOSamples *sPos, ASIOTimeStamp *tStamp) {
    if (!_preparedState)
        return ASE_NotPresent;

    return _preparedState->getSamplePosition(sPos, tStamp);
}

ASIOError TrgkASIOImpl::getLatencies(long *_inputLatency, long *_outputLatency) {
    if (!_preparedState)
        return ASE_NotPresent;
    if (_inputLatency)
        *_inputLatency = _bufferSize;
    if (_outputLatency)
        *_outputLatency = _predictedOutputLatency;
    return ASE_OK;
}
