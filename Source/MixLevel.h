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

#ifndef TRGKASIO_MIXLEVEL_H
#define TRGKASIO_MIXLEVEL_H

#include <cstdint>
#include <vector>

// Sources render on top of the host's samples at the mix level, where full
// scale is 1 << 23, so their sum can exceed full scale without overflowing.

/**
 * Scales 32-bit host samples to the mix level, times 15/16 to leave room for
 * the compression in mixToOutputLevel().
 */
void hostToMixLevel(std::vector<std::vector<int32_t>> &buffer);

/**
 * Scales mix level samples back to 32 bits, compressing what goes past
 * 15/16 of full scale instead of clipping it.
 */
void mixToOutputLevel(std::vector<std::vector<int32_t>> &buffer);

#endif //TRGKASIO_MIXLEVEL_H
