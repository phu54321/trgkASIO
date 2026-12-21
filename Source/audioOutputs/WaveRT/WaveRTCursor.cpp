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

#include "WaveRTCursor.h"
#include <cmath>

uint64_t WaveRTCursor::updatePosition(uint64_t offset, double expectedAdvance) {
    offset %= _bufferFrames;
    uint64_t delta = (offset + _bufferFrames - _offset) % _bufferFrames;
    // delta + wraps * bufferFrames, with wraps chosen to be closest to the expected advance.
    double wraps = std::round((expectedAdvance - (double) delta) / (double) _bufferFrames);
    uint64_t advance = delta + (wraps > 0 ? (uint64_t) wraps * _bufferFrames : 0);
    _offset = offset;
    _played += advance;
    return advance;
}

WaveRTCursor::Fill WaveRTCursor::planFill() const {
    uint64_t end = _played + _bufferFrames;
    if (_played > _written) {
        return {_played, _bufferFrames, 0, true};
    }
    return {_written, end - _written, _written - _played, false};
}
