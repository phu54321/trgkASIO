// Copyright (C) 2026 Hyunwoo Park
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

#ifndef TRGKASIO_OUTPUTRING_H
#define TRGKASIO_OUTPUTRING_H

#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <vector>

#include "../utils/RingBuffer.h"

/**
 * The ring buffer between the poll thread, which pushes the host's blocks,
 * and an output's device thread, which takes frames as the device needs
 * them. Also keeps the fill and latency statistics for the tray tooltip and the logs.
 * Thread-safe.
 */
class OutputRing {
public:
    OutputRing(int channelCount, int sampleRate, size_t blockSize, size_t capacity);

    /**
     * Appends one block of blockSize frames per channel.
     * @param hostTime the host's timestamp for its first frame, in accurateTime() seconds
     * @return false if the ring would overflow, in which case nothing is pushed
     */
    bool push(const std::vector<std::vector<int32_t>> &buffer, double hostTime);

    /** Where taken frames go: interleaved samples of sampleBytes (2 or 4) each. */
    struct Destination {
        uint8_t *data;
        size_t frames;
    };

    /**
     * Records the fill and latency statistics for a device buffer event, then
     * takes frames if the ring holds enough of them (or none at all), writing
     * them across the destinations in order.
     * @param endpointQueued frames the device holds that play before the first frame taken, if known
     * @param positionTime when endpointQueued was measured, in accurateTime() seconds
     * @return whether the frames were taken
     */
    bool take(const Destination *destinations, size_t destinationCount, int sampleBytes,
              std::optional<double> endpointQueued, double positionTime);

    struct BufferedBeforeLoad {
        size_t min;
        double mean;
        // Frames from the host's timestamp for a frame to the device playing
        // it, taken for the next frame at each buffer event that took frames.
        // The mean smooths out when the host's callbacks ran. Excludes the
        // hardware's own latency. Only when the output measures endpointQueued.
        std::optional<double> latencyMean;
        std::optional<double> latencyMax;
    };

    /**
     * Ring buffer fill and latency seen right before each take() since the
     * previous call. Returns std::nullopt if take() was not called.
     */
    std::optional<BufferedBeforeLoad> takeBufferedBeforeLoad();

    // Unlocked reads for trace logging.
    size_t traceReadPos() const { return _ringBufferList[0].readPos(); }
    size_t traceWritePos() const { return _ringBufferList[0].writePos(); }
    size_t capacity() const { return _ringBufferList[0].capacity(); }

private:
    const int _channelCount;
    const int _sampleRate;
    const size_t _blockSize;

    std::mutex _mutex;
    // Everything below is guarded by _mutex.
    std::vector<RingBuffer<int32_t>> _ringBufferList;
    size_t _bufferedBeforeLoadMin = SIZE_MAX;
    uint64_t _bufferedBeforeLoadSum = 0;
    size_t _bufferedBeforeLoadCount = 0;
    double _latencySum = 0;
    double _latencyMax = 0;
    size_t _latencyCount = 0;
    struct PushedBlock {
        int64_t start;    // index among the frames pushed so far
        double hostTime;  // host timestamp of its first frame
    };
    // Blocks still in the ring buffer, oldest first.
    std::deque<PushedBlock> _pushedBlocks;
    int64_t _framesPushed = 0;
    std::vector<int32_t> _takeBuffer;
};

#endif //TRGKASIO_OUTPUTRING_H
