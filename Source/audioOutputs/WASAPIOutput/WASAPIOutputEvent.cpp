// Copyright (C) 2023 Hyun Woo Park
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

#include <Audioclient.h>
#include <Windows.h>
#include <avrt.h>
#include <cassert>
#include <cstdlib>
#include <mmdeviceapi.h>
#include <mutex>

#include "../../utils/AppException.h"
#include "../../logging/EventPerSecondCounter.h"
#include "../../wasapi/WASAPIUtils.h"
#include "../../logging/logger.h"
#include "../../utils/raiiUtils.h"
#include "../AudioOutput.h"
#include "WASAPIOutputEvent.h"
#include "createOutputIAudioClient.h"
#include "spdlog/spdlog.h"
#include "tracy/Tracy.hpp"

WASAPIOutputEvent::WASAPIOutputEvent(const std::shared_ptr<IMMDevice> &pDevice,
                                     const UserPrefSnapshot &pref, int sampleRate,
                                     UINT32 inputBufferSize,
                                     int ringBufferSizeMultiplier,
                                     bool muted,
                                     SynchronizedClock &clock,
                                     std::function<void()> onFailure)
    : AudioOutput(pref->channelCount, sampleRate), _pDevice(pDevice),
      _inputBufferSize(inputBufferSize), _playedSampleCount(0),
      _clock(clock), _onFailure(std::move(onFailure)) {

  ZoneScoped;
  HRESULT hr;

  _pDeviceId = getDeviceId(pDevice);
  if (!FindOutputStreamFormat(pDevice, pref, sampleRate, WASAPIMode::Shared, &_waveFormat,
                              &_pAudioClient)) {
    mainlog->error(
        L"{} Cannot find suitable stream format for output device",
        _pDeviceId);
    throw AppException("FindOutputStreamFormat failed");
  }

  hr = _pAudioClient->GetBufferSize(&_outputBufferSize);
  if (FAILED(hr)) {
    throw AppException("GetBufferSize failed");
  }
  mainlog->info(L"{} WASAPIOutputEvent: - Buffer size: input {}, output {}",
                _pDeviceId, _inputBufferSize, _outputBufferSize);

  size_t ringBufferSize =
      (_inputBufferSize + _outputBufferSize) * ringBufferSizeMultiplier;
  _ring = std::make_unique<OutputRing>(_channelNum, sampleRate,
                                       _inputBufferSize, ringBufferSize);

  if (muted) {
    _mute = std::make_unique<VolumeRAII>(pDevice);
    _mute->setMute(true);
  }

  // TODO: start only when sufficient data is fetched.
  start();
}

WASAPIOutputEvent::~WASAPIOutputEvent() {
  ZoneScoped;

  stop();
}

void WASAPIOutputEvent::start() {
  ZoneScoped;

  if (_playThread.joinable())
    return;

  _stopEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
  try {
    _playThread = std::thread(playThread, this);
  } catch (const std::system_error &e) {
    mainlog->error("Failed to start play thread: {}", e.what());
    CloseHandle(_stopEvent);
    _stopEvent = nullptr;
  }
}

void WASAPIOutputEvent::stop() {
  ZoneScoped;

  if (!_playThread.joinable())
    return;

  // The play thread waits on _stopEvent, so close it only after the thread exits.
  SetEvent(_stopEvent);
  _playThread.join();
  CloseHandle(_stopEvent);
  _stopEvent = nullptr;
}

void WASAPIOutputEvent::pushSamples(
    const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
  ZoneScoped;

  assert(buffer.size() == _channelNum);

  // Callers check started() too; this also covers the output stopping in between.
  if (!_started)
    return;

  mainlog->trace(L"{} pushSamples, readPos {} writePos {} _ringBufferSize {} "
                 L"_inputBufferSize {}, _outputBufferSize {}",
                 _pDeviceId, _ring->traceReadPos(), _ring->traceWritePos(),
                 _ring->capacity(), _inputBufferSize, _outputBufferSize);

  {
    ZoneScopedN("Validating argument buffer size");
    if (buffer.size() != _channelNum) {
      mainlog->error(L"{} Invalid channel count: expected {}, got {}",
                     _pDeviceId, _channelNum, buffer.size());
      return;
    }

    if (buffer[0].size() != _inputBufferSize) {
      mainlog->error(L"{} Invalid chunk length: expected {}, got {}",
                     _pDeviceId, _inputBufferSize, buffer[0].size());
      return;
    }
  }

  bool write_overflow = false;
  {
    ZoneScopedN("Buffer copying");
    write_overflow = !_ring->push(buffer, hostTime);
  }

  // Logging may take long, so do this outside of the _mutex
  if (write_overflow) {
    mainlog->warn(L"{} [++++++++++] Write overflow!", _pDeviceId);
    return;
  }
}

HRESULT WASAPIOutputEvent::LoadData(
    const std::shared_ptr<IAudioRenderClient> &pRenderClient) {
  if (!pRenderClient) {
    return E_INVALIDARG;
  }

  ZoneScoped;

  BYTE *pData;
  HRESULT hr;

  size_t writeBufferSize = _outputBufferSize;
  UINT32 paddingFrames = 0;
  hr = _pAudioClient->GetCurrentPadding(&paddingFrames);
  if (FAILED(hr)) {
    mainlog->error(L"{} GetCurrentPadding failed (0x{:08X})", _pDeviceId,
                   (uint32_t)hr);
    return hr;
  }
  writeBufferSize -= paddingFrames;

  {
    ZoneScopedN("GetBuffer");
    hr = pRenderClient->GetBuffer(writeBufferSize, &pData);
    if (FAILED(hr)) {
      mainlog->error(L"{} _pRenderClient->GetBuffer({}) failed, (0x{:08X})",
                     _pDeviceId, writeBufferSize, (uint32_t)hr);
      return hr;
    }
  }

  UINT32 sampleSize = _waveFormat.Format.wBitsPerSample / 8;

  mainlog->trace(L"{} LoadData, readPos {} writePos {} ringSize {} get {}",
                 _pDeviceId, _ring->traceReadPos(), _ring->traceWritePos(),
                 _ring->capacity(), writeBufferSize);

  bool skipped = false;
  {
    ZoneScopedN("Buffer copying");

    OutputRing::Destination destination{pData, writeBufferSize};
    if (_ring->take(destination, (int)sampleSize, std::nullopt, 0)) {
      _playedSampleCount += writeBufferSize;
    } else {
      memset(pData, 0, sampleSize * _channelNum * writeBufferSize);
      skipped = true;
    }

    hr = pRenderClient->ReleaseBuffer(writeBufferSize, 0);
  }
  // mainlog->warn may take long, so this logging should be done outside
  // the ring buffer lock.
  if (FAILED(hr)) {
    mainlog->error(L"{} _pRenderClient->ReleaseBuffer({}) failed, (0x{:08X})",
                   _pDeviceId, writeBufferSize, (uint32_t)hr);
    return hr;
  }
  if (skipped) {
    mainlog->warn(L"{} [----------] Skipped pushing to wasapi", _pDeviceId);
  }

  return S_OK;
}

/////

DWORD WINAPI WASAPIOutputEvent::playThread(LPVOID pThis) {
  HRESULT hr;

  auto *pDriver = static_cast<WASAPIOutputEvent *>(pThis);

  // The output stays not-started, so RunningState stops pushing to it.
  auto fail = [pDriver](const wchar_t *step, HRESULT hr) -> DWORD {
    mainlog->error(L"{} Play thread failed at {} (0x{:08X}). "
                   L"Stopping this output.",
                   pDriver->_pDeviceId, step, (uint32_t)hr);
    pDriver->_onFailure();
    return (DWORD)-1;
  };

  ComInitializer comInitializer;
  if (!comInitializer.initialized())
    return fail(L"CoInitialize", E_FAIL);

  auto pAudioClient = pDriver->_pAudioClient;

  // Create an event handle and register it for
  // buffer-event notifications.
  HANDLE hEvent_ = CreateEvent(nullptr, FALSE, FALSE, nullptr);
  auto hEvent = make_autoclose(hEvent_);

  hr = pAudioClient->SetEventHandle(hEvent.get());
  if (FAILED(hr))
    return fail(L"SetEventHandle", hr);

  IAudioRenderClient *pRenderClient_ = nullptr;
  hr = pAudioClient->GetService(__uuidof(IAudioRenderClient),
                                (void **)&pRenderClient_);
  if (FAILED(hr))
    return fail(L"GetService", hr);
  auto pRenderClient = make_autorelease(pRenderClient_);

  // Ask MMCSS to temporarily boost the runThread priority
  // to reduce the possibility of glitches while we play.
  DWORD taskIndex = 0;
  if (AvSetMmThreadCharacteristics(TEXT("Pro Audio"), &taskIndex)) {
    mainlog->debug(L"{} Play thread joined MMCSS Pro Audio (task index {}, "
                  L"thread priority {})",
                  pDriver->_pDeviceId, taskIndex,
                  GetThreadPriority(GetCurrentThread()));
  } else {
    mainlog->error(L"{} AvSetMmThreadCharacteristics failed ({}), thread "
                   L"priority {}",
                   pDriver->_pDeviceId, GetLastError(),
                   GetThreadPriority(GetCurrentThread()));
  }

  // Pre-load the first buffer with data
  // from the audio source before starting the stream.
  hr = pDriver->LoadData(pRenderClient);
  if (FAILED(hr))
    return fail(L"LoadData", hr);

  hr = pAudioClient->Start(); // Start playing.
  if (FAILED(hr))
    return fail(L"Start", hr);

  pDriver->_started = true;

  HANDLE events[2] = {pDriver->_stopEvent, hEvent.get()};
  EventPerSecondCounter audioOutputCounter{
      L"[WASAPIOutputEvent::playThread] Audio output callback to " +
          pDriver->_pDeviceId,
      10};

  // Buffer events stop arriving when the device is removed, so wake up
  // periodically to detect it.
  const DWORD stallTimeoutMs = 500;

  while (true) {
    DWORD waitResult =
        WaitForMultipleObjects(2, events, FALSE, stallTimeoutMs);
    if (waitResult == WAIT_OBJECT_0) {
      break; // Stop requested
    }

    if (waitResult == WAIT_OBJECT_0 + 1) {
      // Grab the next empty buffer from the audio _pDevice.
      ZoneScopedN("WASAPIOutputEvent::playThread");
      audioOutputCounter.tick();
      hr = pDriver->LoadData(pRenderClient);
      pDriver->_clock.tick();
    } else if (waitResult == WAIT_TIMEOUT) {
      mainlog->warn(L"{} No buffer event for {}ms", pDriver->_pDeviceId,
                    stallTimeoutMs);
      UINT32 paddingFrames;
      hr = pAudioClient->GetCurrentPadding(&paddingFrames);
    } else {
      fail(L"WaitForMultipleObjects", HRESULT_FROM_WIN32(GetLastError()));
      break;
    }

    if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
      fail(L"device removed or reconfigured", hr);
      break;
    }
  }

  pDriver->_started = false;

  hr = pAudioClient->Stop(); // Stop playing.
  if (FAILED(hr))
    return -1;

  return 0;
}
