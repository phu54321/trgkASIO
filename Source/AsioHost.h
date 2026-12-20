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

#ifndef TRGKASIO_ASIOHOST_H
#define TRGKASIO_ASIOHOST_H

#include <cstdint>
#include <vector>

/**
 * The ASIO host as seen by RunningState. Implemented by PreparedState.
 */
class AsioHost {
public:
    virtual ~AsioHost() = default;

    /**
     * Copies the host-filled ASIO buffer into `out`, asks the host to fill
     * the other half of the double buffer, and advances the sample position.
     * Returns the time, in accurateTime() seconds, of the bufferSwitch in which
     * the host filled `out`: the host's timestamp for its first frame.
     */
    virtual double pull(std::vector<std::vector<int32_t>> &out) = 0;
};

#endif //TRGKASIO_ASIOHOST_H
