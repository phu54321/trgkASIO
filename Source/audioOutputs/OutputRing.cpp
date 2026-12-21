// Copyright (C) 2026 Hyunwoo Park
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

#include "OutputRing.h"
#include <algorithm>
#include <cassert>

OutputRing::OutputRing(int channelCount, int sampleRate, size_t blockSize, size_t capacity)
        : _channelCount(channelCount), _sampleRate(sampleRate), _blockSize(blockSize) {
    for (int i = 0; i < channelCount; i++) {
        _ringBufferList.emplace_back(capacity);
    }
}

bool OutputRing::push(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    auto inputSize = buffer[0].size();
    std::lock_guard guard(_mutex);
    if (_ringBufferList[0].size() + inputSize >= _ringBufferList[0].capacity()) {
        return false;
    }
    for (int ch = 0; ch < _channelCount; ch++) {
        auto res = _ringBufferList[ch].push(buffer[ch].data(), inputSize);
        assert(res);
    }
    _pushedBlocks.push_back({_framesPushed, hostTime});
    _framesPushed += (int64_t) inputSize;
    return true;
}

bool OutputRing::take(const Destination *destinations, size_t destinationCount, int sampleBytes,
                      std::optional<double> endpointQueued, double positionTime) {
    size_t frames = 0;
    for (size_t i = 0; i < destinationCount; i++) frames += destinations[i].frames;

    std::lock_guard guard(_mutex);

    auto buffered = _ringBufferList[0].size();
    _bufferedBeforeLoadMin = std::min(_bufferedBeforeLoadMin, buffered);
    _bufferedBeforeLoadSum += buffered;
    _bufferedBeforeLoadCount++;
    // The next frame taken plays once the endpoint has played what it holds,
    // unless this event plays silence instead.
    int64_t next = _framesPushed - (int64_t) buffered;
    while (!_pushedBlocks.empty() && _pushedBlocks.front().start + (int64_t) _blockSize <= next)
        _pushedBlocks.pop_front();
    if (endpointQueued && buffered >= frames && !_pushedBlocks.empty()) {
        auto &block = _pushedBlocks.front();
        double hostTime = block.hostTime + (double) (next - block.start) / _sampleRate;
        double latency = *endpointQueued + (positionTime - hostTime) * _sampleRate;
        _latencySum += latency;
        _latencyMax = std::max(_latencyMax, latency);
        _latencyCount++;
    }

    if (buffered < frames) return false;

    _takeBuffer.resize(frames);
    for (int ch = 0; ch < _channelCount; ch++) {
        _ringBufferList[ch].get(_takeBuffer.data(), frames);
        auto p = _takeBuffer.data();
        for (size_t i = 0; i < destinationCount; i++) {
            auto &destination = destinations[i];
            auto pEnd = p + destination.frames;
            if (sampleBytes == 2) {
                auto out = reinterpret_cast<int16_t *>(destination.data) + ch;
                for (; p != pEnd; p++) {
                    *out = (int16_t) ((*p) >> 16);
                    out += _channelCount;
                }
            } else if (sampleBytes == 4) {
                auto out = reinterpret_cast<int32_t *>(destination.data) + ch;
                for (; p != pEnd; p++) {
                    *out = *p;
                    out += _channelCount;
                }
            } else {
                p = pEnd;
            }
        }
    }
    return true;
}

std::optional<OutputRing::BufferedBeforeLoad> OutputRing::takeBufferedBeforeLoad() {
    std::lock_guard guard(_mutex);
    if (_bufferedBeforeLoadCount == 0)
        return std::nullopt;
    BufferedBeforeLoad result{
            _bufferedBeforeLoadMin,
            (double) _bufferedBeforeLoadSum / _bufferedBeforeLoadCount};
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
