// Copyright (C) 2024 Hyunwoo Park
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

#pragma once

#ifndef TRGKASIO_AUDIOOUTPUT_H
#define TRGKASIO_AUDIOOUTPUT_H

#include <Windows.h>
#include <memory>
#include <optional>
#include <vector>

#include "OutputRing.h"

class AudioOutput {
public:
  AudioOutput(int channelNum, int sampleRate)
      : _channelNum(channelNum), _sampleRate(sampleRate) {}
  virtual ~AudioOutput() = default;

  /**
   * Push samples to ring central queue. This will be printed to asio.
   * @param buffer `sample = buffer[channel][sampleIndex]`
   * @param hostTime the host's timestamp for the first sample, in
   *        accurateTime() seconds
   */
  virtual void pushSamples(const std::vector<std::vector<int32_t>> &buffer,
                           double hostTime) = 0;

  /**
   * Check if output sink has finished initializing and is ready to accept the
   * data.
   * @return
   */
  virtual bool started() = 0;

  // What the poll thread and the tray tooltip read from the main output.

  /** Name of the backend, for the tray tooltip. */
  virtual const wchar_t *backendName() const = 0;

  /** Size of the device buffer, in frames. */
  virtual size_t deviceBufferFrames() const = 0;

  /** Frames from the ring buffer the device has taken, excluding silence. */
  virtual int64_t playedSampleCount() const = 0;

  /**
   * Ring buffer fill and latency seen right before each buffer event took its
   * frames, since the previous call. Returns std::nullopt if no event came.
   * Thread-safe.
   */
  virtual std::optional<OutputRing::BufferedBeforeLoad> takeBufferedBeforeLoad() = 0;

  /**
   * For an output whose device clock drives the host's callbacks directly:
   * the event that signals when the host should run one. Null for outputs fed
   * through the ring buffer, which follow the poll thread's own clock.
   */
  virtual HANDLE hostClockEvent() { return nullptr; }

  /**
   * Starts an output that drives the host's callbacks. Called by the poll
   * thread whenever it holds the graph, so the device doesn't play ahead of the
   * thread that answers its events; calls after the first do nothing. Other
   * outputs start when they open.
   * @return false if this call failed to start the output, which stays off
   */
  virtual bool startHostClock() { return true; }

  /**
   * Called by the poll thread when hostClockEvent() signals. Returns whether
   * the host should run a callback now, false for a spurious signal.
   */
  virtual bool hostClockTick() { return true; }

  /**
   * Whether the output has stopped and asks to be opened again, which a hard
   * reset does. For outputs that can't reopen themselves without stalling the
   * poll thread. Thread-safe.
   */
  virtual bool needsReopen() const { return false; }

protected:
  const int _channelNum;
  const int _sampleRate;
};

using AudioOutputPtr = std::shared_ptr<AudioOutput>;

#endif // TRGKASIO_AUDIOOUTPUT_H
