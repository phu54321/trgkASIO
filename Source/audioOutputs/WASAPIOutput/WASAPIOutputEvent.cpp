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

#include <Audioclient.h>
#include <Windows.h>
#include <avrt.h>
#include <cassert>
#include <cstdlib>
#include <mmdeviceapi.h>
#include <mutex>

#include "../../utils/AppException.h"
#include "../../utils/EventPerSecondCounter.h"
#include "../../utils/WASAPIUtils.h"
#include "../../utils/logger.h"
#include "../../utils/raiiUtils.h"
#include "../AudioOutput.h"
#include "WASAPIOutputEvent.h"
#include "createOutputIAudioClient.h"
#include "spdlog/spdlog.h"
#include "tracy/Tracy.hpp"

namespace {
constexpr double kClockSettleSec = 2;
constexpr double kClockMinSpanSec = 5;
} // namespace

WASAPIOutputEvent::WASAPIOutputEvent(const IMMDevicePtr &pDevice,
                                     const UserPrefPtr &pref, int sampleRate,
                                     UINT32 inputBufferSize, WASAPIMode mode,
                                     int ringBufferSizeMultiplier,
                                     SynchronizedClock &clock)
    : AudioOutput(pref->channelCount, sampleRate), _pDevice(pDevice),
      _inputBufferSize(inputBufferSize), _mode(mode), _playedSampleCount(0),
      _clock(clock) {

  ZoneScoped;
  HRESULT hr;

  _pDeviceId = getDeviceId(pDevice);
  if (!FindOutputStreamFormat(pDevice, pref, sampleRate, mode, &_waveFormat,
                              &_pAudioClient)) {
    mainlog->error(
        L"{} Cannot find suitable stream for mat for output _pDevice",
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
  for (int i = 0; i < _channelNum; i++) {
    _ringBufferList.emplace_back(ringBufferSize);
  }

  _loadDataBuffer.resize(_outputBufferSize);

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

  auto inputSize = buffer[0].size();

  {
    auto &rb0 = _ringBufferList[0];
    mainlog->trace(L"{} pushSamples, readPos {} writePos {} _ringBufferSize {} "
                   L"_inputBufferSize {}, _outputBufferSize {}",
                   _pDeviceId, rb0.readPos(), rb0.writePos(), rb0.capacity(),
                   _inputBufferSize, _outputBufferSize);
  }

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

    std::lock_guard guard(_ringBufferMutex);
    if (_ringBufferList[0].size() + inputSize >=
        _ringBufferList[0].capacity()) {
      write_overflow = true;
    } else {
      for (int ch = 0; ch < _channelNum; ch++) {
        auto res = _ringBufferList[ch].push(buffer[ch].data(), inputSize);
        assert(res);
      }
      _pushedBlocks.push_back({_framesPushed, hostTime});
      _framesPushed += (int64_t)inputSize;
    }
  }

  // Logging may take long, so do this outside of the _mutex
  if (write_overflow) {
    mainlog->warn(L"{} [++++++++++] Write overflow!", _pDeviceId);
    return;
  }
}

std::optional<double> WASAPIOutputEvent::deviceRatePpm() {
  std::lock_guard guard(_clockMutex);
  if (!_clockAnchor)
    return std::nullopt;
  double elapsed = _clockLatest.time - _clockAnchor->time;
  // One frame of position error is 1e6 / (sampleRate * elapsed) ppm.
  if (elapsed < kClockMinSpanSec)
    return std::nullopt;
  double rate = (_clockLatest.frames - _clockAnchor->frames) / elapsed;
  return (rate / _sampleRate - 1) * 1e6;
}

std::optional<WASAPIOutputEvent::BufferedBeforeLoad>
WASAPIOutputEvent::takeBufferedBeforeLoad() {
  std::lock_guard guard(_ringBufferMutex);
  if (_bufferedBeforeLoadCount == 0)
    return std::nullopt;
  BufferedBeforeLoad result{
      _bufferedBeforeLoadMin,
      (double)_bufferedBeforeLoadSum / _bufferedBeforeLoadCount};
  if (_latencyCount > 0) {
    result.latencyMean = _latencySum / _latencyCount;
    result.latencyMax = _latencyMax;
  }
  _bufferedBeforeLoadMin = SIZE_MAX;
  _bufferedBeforeLoadSum = 0;
  _bufferedBeforeLoadCount = 0;
  _latencySum = 0;
  _latencyMax = 0;
  _latencyCount = 0;
  return result;
}

HRESULT WASAPIOutputEvent::LoadData(
    const std::shared_ptr<IAudioRenderClient> &pRenderClient,
    IAudioClock *pAudioClock) {
  if (!pRenderClient) {
    return E_INVALIDARG;
  }

  ZoneScoped;

  BYTE *pData;
  HRESULT hr;

  size_t writeBufferSize = _outputBufferSize;
  if (_mode == WASAPIMode::Shared) {
    UINT32 paddingFrames = 0;
    hr = _pAudioClient->GetCurrentPadding(&paddingFrames);
    if (FAILED(hr)) {
      mainlog->error(L"{} GetCurrentPadding failed (0x{:08X})", _pDeviceId,
                     (uint32_t)hr);
      return hr;
    }
    writeBufferSize -= paddingFrames;
  }

  // Frames the endpoint has not played yet. Every exclusive-mode release is
  // one whole buffer, but the released count and the device position can
  // differ by whole buffers taken while the stream starts, so only the
  // position within the current buffer is meaningful.
  std::optional<double> endpointQueued;
  double positionTime = 0;
  if (_mode == WASAPIMode::Exclusive && pAudioClock) {
    UINT64 position, qpcPosition;
    if (SUCCEEDED(pAudioClock->GetPosition(&position, &qpcPosition))) {
      auto played = (int64_t)(position * _sampleRate / _clockFrequency);
      auto m = (int64_t)_outputBufferSize;
      endpointQueued = (double)((((int64_t)_framesReleased - played) % m + m) % m);

      // qpcPosition is in 100ns units of the performance counter.
      ClockSample sample{(double)qpcPosition * 1e-7,
                         (double)position * _sampleRate / _clockFrequency};
      positionTime = sample.time;
      std::lock_guard guard(_clockMutex);
      if (!_clockFirst)
        _clockFirst = sample;
      // Skip the stream start, where the position may not advance steadily yet.
      if (!_clockAnchor && sample.time - _clockFirst->time >= kClockSettleSec)
        _clockAnchor = sample;
      _clockLatest = sample;
    }
  }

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

  {
    auto &rb0 = _ringBufferList[0];
    mainlog->trace(L"{} LoadData, readPos {} writePos {} ringSize {} get {}",
                   _pDeviceId, rb0.readPos(), rb0.writePos(), rb0.capacity(),
                   writeBufferSize);
  }

  bool skipped = false;
  {
    ZoneScopedN("Buffer copying");

    std::lock_guard guard(_ringBufferMutex);

    auto buffered = _ringBufferList[0].size();
    _bufferedBeforeLoadMin = std::min(_bufferedBeforeLoadMin, buffered);
    _bufferedBeforeLoadSum += buffered;
    _bufferedBeforeLoadCount++;
    // The next frame taken plays once the endpoint has played what it holds,
    // unless this event plays silence instead.
    int64_t next = _framesPushed - (int64_t)buffered;
    while (!_pushedBlocks.empty() &&
           _pushedBlocks.front().start + (int64_t)_inputBufferSize <= next)
      _pushedBlocks.pop_front();
    if (endpointQueued && buffered >= writeBufferSize && !_pushedBlocks.empty()) {
      auto &block = _pushedBlocks.front();
      double hostTime = block.hostTime + (double)(next - block.start) / _sampleRate;
      double latency = *endpointQueued + (positionTime - hostTime) * _sampleRate;
      _latencySum += latency;
      _latencyMax = std::max(_latencyMax, latency);
      _latencyCount++;
    }

    if (buffered < writeBufferSize) {
      memset(pData, 0, sampleSize * _channelNum * writeBufferSize);
      skipped = true;
    } else {
      for (unsigned ch = 0; ch < _channelNum; ch++) {
        _ringBufferList[ch].get(_loadDataBuffer.data(), writeBufferSize);
        if (sampleSize == 2) {
          auto out = reinterpret_cast<int16_t *>(pData) + ch;
          auto pStart = _loadDataBuffer.data();
          auto pEnd = _loadDataBuffer.data() + writeBufferSize;
          for (auto p = pStart; p != pEnd; p++) {
            *out = (int16_t)((*p) >> 16);
            out += _channelNum;
          }
        } else if (sampleSize == 4) {
          auto out = reinterpret_cast<int32_t *>(pData) + ch;
          auto pStart = _loadDataBuffer.data();
          auto pEnd = _loadDataBuffer.data() + writeBufferSize;
          for (auto p = pStart; p != pEnd; p++) {
            *out = *p;
            out += _channelNum;
          }
        }
      }

      _playedSampleCount += writeBufferSize;
    }

    hr = pRenderClient->ReleaseBuffer(writeBufferSize, 0);
  }
  if (SUCCEEDED(hr)) {
    _framesReleased += writeBufferSize;
  }

  // mainlog->warn may take long, so this logging should be done outside
  // _ringBufferMutex lock.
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

  IAudioClock *pAudioClock_ = nullptr;
  std::shared_ptr<IAudioClock> pAudioClock;
  if (SUCCEEDED(pAudioClient->GetService(__uuidof(IAudioClock),
                                         (void **)&pAudioClock_)) &&
      SUCCEEDED(pAudioClock_->GetFrequency(&pDriver->_clockFrequency))) {
    pAudioClock = make_autorelease(pAudioClock_);
  } else {
    if (pAudioClock_)
      pAudioClock_->Release();
    mainlog->warn(L"{} IAudioClock unavailable, latency is not measured",
                  pDriver->_pDeviceId);
  }

  // Ask MMCSS to temporarily boost the runThread priority
  // to reduce the possibility of glitches while we play.
  DWORD taskIndex = 0;
  if (AvSetMmThreadCharacteristics(TEXT("Pro Audio"), &taskIndex)) {
    mainlog->info(L"{} Play thread joined MMCSS Pro Audio (task index {}, "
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
  hr = pDriver->LoadData(pRenderClient, pAudioClock.get());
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

  // An exclusive-mode buffer not refilled within one period plays stale data,
  // and WASAPI reports no error for it, so watch the gap between events.
  const double period =
      (double)pDriver->_outputBufferSize / pDriver->_sampleRate;
  double lastEventTime = accurateTime();
  double lastLoadDuration = 0;

  while (true) {
    DWORD waitResult =
        WaitForMultipleObjects(2, events, FALSE, stallTimeoutMs);
    if (waitResult == WAIT_OBJECT_0) {
      break; // Stop requested
    }

    if (waitResult == WAIT_OBJECT_0 + 1) {
      // Grab the next empty buffer from the audio _pDevice.
      ZoneScopedN("WASAPIOutputEvent::playThread");
      double eventTime = accurateTime();
      double interval = eventTime - lastEventTime;
      lastEventTime = eventTime;

      audioOutputCounter.tick();
      hr = pDriver->LoadData(pRenderClient, pAudioClock.get());
      pDriver->_clock.tick();

      if (pDriver->_mode == WASAPIMode::Exclusive && interval > 1.5 * period) {
        mainlog->warn(L"{} Late buffer event: {:.2f}ms since the previous one "
                      L"(period {:.2f}ms, previous LoadData {:.2f}ms)",
                      pDriver->_pDeviceId, interval * 1000, period * 1000,
                      lastLoadDuration * 1000);
      }
      lastLoadDuration = accurateTime() - eventTime;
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
