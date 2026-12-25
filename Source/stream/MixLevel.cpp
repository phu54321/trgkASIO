// Copyright (C) 2024, 2026 Hyunwoo Park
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

#include "MixLevel.h"
#include <cmath>

namespace {

double clampSample(double sample) {
    const float compressionPadding = 0.0625;  // 1 / 16
    const float compressionThresholdHigh = 1 - compressionPadding;
    const float compressionThresholdLow = -compressionThresholdHigh;

    if (sample > compressionThresholdHigh) {
        auto overflow = sample - compressionThresholdHigh;
        return compressionThresholdHigh + compressionPadding * std::tanh(overflow / compressionPadding);
    } else if (sample < compressionThresholdLow) {
        auto overflow = sample - compressionThresholdLow;
        return compressionThresholdLow + compressionPadding * std::tanh(overflow / compressionPadding);
    } else {
        return sample;
    }
}

} // namespace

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
