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
     * Copies the half of the double buffer that the latest switchBuffer() handed
     * to the host, silence before the first, into `out`. Returns the time, in
     * accurateTime() seconds, of that bufferSwitch: the host's timestamp for the
     * first frame of `out`. The host may still be writing it until it signals
     * outputReady.
     */
    virtual double readBuffer(std::vector<std::vector<int32_t>> &out) = 0;

    /**
     * Asks the host to fill the other half of the double buffer, and advances
     * the sample position.
     */
    virtual void switchBuffer() = 0;
};

#endif //TRGKASIO_ASIOHOST_H
