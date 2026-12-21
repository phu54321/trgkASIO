// Copyright (C) 2023 Hyunwoo Park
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

#include <cstring>
#include <Windows.h>
#include <spdlog/spdlog.h>
#include "TrgkASIOImpl.h"
#include "res/resource.h"
#include "utils/json.hpp"
#include "audioOutputs/WASAPIOutput/createOutputIAudioClient.h"
#include "utils/raiiUtils.h"
#include "RunningState.h"
#include "audioOutputs/WdmKs/WdmKsOutput.h"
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

    auto defaultDevice = getDefaultOutputDevice();
    auto defaultDeviceId = defaultDevice ? getDeviceId(defaultDevice) : L"";
    // The first target found becomes the main output.
    auto devices = resolveOutputDevices(pref->deviceIdList, defaultDeviceId);
    if (devices.empty()) {
        throw AppException("No target device(s) found...");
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

UserPrefPtr TrgkASIOImpl::loadPrefForMainOutput() const {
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
    // are skipped when they are opened.
    int sampleRate = static_cast<int>(_sampleRate);
    if (!FindOutputStreamFormat(_mainDevice, loadPrefForMainOutput(), sampleRate, WASAPIMode::Exclusive))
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
    _preparedState = std::make_shared<PreparedState>(_mainDevice, _sampleRate, _bufferSize, _channelCount,
                                                     callbacks);
    _preparedState->InitASIOBufferInfo(bufferInfos, numChannels);
    _predictedOutputLatency = predictOutputLatency();

    return ASE_OK;
}

long TrgkASIOImpl::predictOutputLatency() const {
    auto pref = loadPrefForMainOutput();
    auto backend = OutputGraph::mainOutputBackend(*pref, _mainDevice);
    if (backend == OutputBackend::WdmKsDirect) {
        // A block filled in one bufferSwitch is written into the device at the
        // next one, into the half that just played, and plays after the other half.
        mainlog->info("Predicted output latency {} frames (WDM-KS direct)", 2 * _bufferSize);
        return 2 * _bufferSize;
    }
    if (backend == OutputBackend::WdmKs) {
        // Each notification takes what played since the previous one, half a buffer,
        // with the other half still to play. Uses the requested buffer size, which
        // the driver may adjust.
        auto bufferFrames = WdmKsOutput::requestedBufferFrames(*pref, _mainDevice, _bufferSize, _sampleRate, false);
        auto half = (long) bufferFrames / 2;
        auto latency = lround(RunningState::expectedOutputLatency(_bufferSize, half, half, _sampleRate));
        mainlog->info("Predicted output latency {} frames (WDM-KS buffer {})", latency, bufferFrames);
        return latency;
    }

    // The main output opens only on start(), so open it once here for its buffer size.
    std::shared_ptr<IAudioClient> client;
    UINT32 outputBufferSize = 0;
    if (!FindOutputStreamFormat(_mainDevice, pref, _sampleRate, WASAPIMode::Exclusive,
                                nullptr, &client)
        || FAILED(client->GetBufferSize(&outputBufferSize))) {
        mainlog->warn("Cannot open the main output to predict its latency");
        return 2 * _bufferSize;
    }
    // The WASAPI output takes and then holds one whole buffer per event.
    auto latency = lround(RunningState::expectedOutputLatency(_bufferSize, (long) outputBufferSize,
                                                              (long) outputBufferSize, _sampleRate));
    mainlog->info("Predicted output latency {} frames (main output buffer {})", latency, outputBufferSize);
    return latency;
}

ASIOError TrgkASIOImpl::disposeBuffers() {
    ZoneScoped;
    stop();

    // wait for the play thread to finish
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
    if (_preparedState) {
        _preparedState->outputReady();
    }
    return ASE_OK;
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
