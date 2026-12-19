// Copyright (C) 2024 Hyunwoo Park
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

#pragma once

#ifndef TRGKASIO_AUDIOOUTPUT_H
#define TRGKASIO_AUDIOOUTPUT_H

#include <memory>
#include <vector>

class AudioOutput {
public:
  AudioOutput(int channelNum, int sampleRate)
      : _channelNum(channelNum), _sampleRate(sampleRate) {}
  virtual ~AudioOutput() = default;

  /**
   * Push samples to ring central queue. This will be printed to asio.
   * @param buffer `sample = buffer[channel][sampleIndex]`
   */
  virtual void pushSamples(const std::vector<std::vector<int32_t>> &buffer) = 0;

  /**
   * Check if output sink has finished initializing and is ready to accept the
   * data.
   * @return
   */
  virtual bool started() = 0;

  /**
   * Asynchronously restarts the stream on the same device, discarding queued
   * samples. started() is false until the stream is running again.
   */
  virtual void requestRestart() = 0;

protected:
  const int _channelNum;
  const int _sampleRate;
};

using AudioOutputPtr = std::shared_ptr<AudioOutput>;

#endif // TRGKASIO_AUDIOOUTPUT_H
