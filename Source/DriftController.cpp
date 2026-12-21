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

#include "DriftController.h"
#include <algorithm>

namespace {
    constexpr double kDriftMaxPpm = 500;
    constexpr double kDriftKp = 2;    // ppm per frame of error
    constexpr double kDriftKi = 0.2;  // ppm per frame of error, added every update
    constexpr double kDriftLevelMaxPpm = 300;  // cap on the fill term next to the device rate
}

double DriftController::update(double meanFill, double targetFill, std::optional<double> deviceRatePpm) {
    double error = meanFill - targetFill;
    if (deviceRatePpm) {
        // A faster device consumes faster: poll sooner.
        double levelPpm = std::clamp(kDriftKp * error, -kDriftLevelMaxPpm, kDriftLevelMaxPpm);
        _ppm = std::clamp(-*deviceRatePpm + levelPpm, -kDriftMaxPpm, kDriftMaxPpm);
        // Continue smoothly if the measurement goes away.
        _integralPpm = std::clamp(-*deviceRatePpm, -kDriftMaxPpm, kDriftMaxPpm);
    } else {
        _integralPpm = std::clamp(_integralPpm + kDriftKi * error, -kDriftMaxPpm, kDriftMaxPpm);
        _ppm = std::clamp(_integralPpm + kDriftKp * error, -kDriftMaxPpm, kDriftMaxPpm);
    }
    return _ppm;
}
