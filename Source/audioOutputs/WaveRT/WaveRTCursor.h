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

#ifndef TRGKASIO_WAVERTCURSOR_H
#define TRGKASIO_WAVERTCURSOR_H

#include <cstdint>

/**
 * Play and write positions in a WaveRT cyclic buffer, counted in frames since
 * the stream started.
 */
class WaveRTCursor {
public:
    explicit WaveRTCursor(uint64_t bufferFrames) : _bufferFrames(bufferFrames) {}

    /**
     * Advances the play position to a position read from the device.
     * @param offset the device position, in frames into the buffer
     * @param expectedAdvance frames expected to have played since the last
     *        update, from the elapsed time. The offset alone can't tell how
     *        many times the buffer wrapped, so this picks the advance closest
     *        to it.
     * @return frames played since the last update
     */
    uint64_t updatePosition(uint64_t offset, double expectedAdvance);

    struct Fill {
        uint64_t start;   // first frame to write
        uint64_t frames;  // frames to write from start
        uint64_t queued;  // frames written but not played yet, before this fill
        bool resynced;    // the play position had passed what was written
    };

    /** Frames to write so that the buffer holds data up to a whole buffer ahead of the play position. */
    Fill planFill() const;

    /** Marks a planned fill as written. */
    void commit(const Fill &fill) { _written = fill.start + fill.frames; }

    uint64_t played() const { return _played; }
    uint64_t written() const { return _written; }
    uint64_t bufferFrames() const { return _bufferFrames; }

private:
    const uint64_t _bufferFrames;
    uint64_t _offset = 0;
    uint64_t _played = 0;
    uint64_t _written = 0;
};

#endif //TRGKASIO_WAVERTCURSOR_H
