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

#include "MixLevel.h"
#include "utils/clampSample.h"

void hostToMixLevel(std::vector<std::vector<int32_t>> &buffer) {
    for (auto &channel: buffer) {
        for (int32_t &sample: channel) {
            sample >>= 8;
            sample -= (sample >> 4);
        }
    }
}

void mixToOutputLevel(std::vector<std::vector<int32_t>> &buffer) {
    for (auto &channel: buffer) {
        for (int32_t &sample: channel) {
            double normalizedSample = sample / (double) (1 << 23);
            sample = (int32_t) (0x7fffffff * clampSample(normalizedSample));
        }
    }
}
