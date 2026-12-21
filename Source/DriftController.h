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

#ifndef TRGKASIO_DRIFTCONTROLLER_H
#define TRGKASIO_DRIFTCONTROLLER_H

#include <optional>

/**
 * Drift correction for the poll interval. The poll interval runs on the
 * system clock while the main output consumes on the device clock. When the
 * main output measures its device clock rate, the interval follows that rate,
 * and a proportional term on the ring buffer fill removes what skips and
 * overflows left behind. Otherwise a PI controller on the fill does both.
 */
class DriftController {
public:
    /**
     * Call at a fixed interval; the integral term assumes it.
     * @param deviceRatePpm device clock rate relative to the system clock,
     *        or std::nullopt if not measured.
     * @return the poll interval adjustment in ppm. Positive polls slower.
     */
    double update(double meanFill, double targetFill, std::optional<double> deviceRatePpm);

    double ppm() const { return _ppm; }

private:
    double _integralPpm = 0;
    double _ppm = 0;
};

#endif //TRGKASIO_DRIFTCONTROLLER_H
