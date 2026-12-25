// Copyright (C) 2024 Hyunwoo Park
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

//
// Created by whyask37 on 2024-10-27.
//

#ifndef TRGKASIO_EVENTPERSECONDCOUNTER_H
#define TRGKASIO_EVENTPERSECONDCOUNTER_H

#include "../utils/accurateTime.h"
#include <algorithm>
#include <functional>
#include <utility>
#include <vector>
#include <string>
#include "logger.h"

class EventPerSecondCounter {
public:
    const int logMinimumCount = 5000;

    EventPerSecondCounter(std::wstring label, double logInterval = 5.0) : _label(std::move(label)),
                                                                          _logInterval(logInterval) {
        _lastTickTime = _tickStart = accurateTime();
    }

    ~EventPerSecondCounter() = default;

    void tick() {
        double now = accurateTime();
        _tickDurations.push_back(now - _lastTickTime);
        _lastTickTime = now;

        if (_tickDurations.size() >= logMinimumCount && now - _tickStart >= _logInterval) {
            double avgTickDuration = (now - _tickStart) / _tickDurations.size();

            auto last1PercentDuration = largestFraction(0.01);
            auto last01PercentDuration = largestFraction(0.001);

            mainlog->debug(L"{} avg {:.1f}PS, low 1p {:.1f}PS 0.1p {:.1f}PS", _label, 1 / avgTickDuration,
                          1 / last1PercentDuration, 1 / last01PercentDuration);

            _tickStart = now;
            _tickDurations.clear();
        }
    }

private:
    /**
     * Duration at the boundary of the longest `fraction` of ticks, interpolated
     * between neighboring ranks. Reorders _tickDurations.
     */
    double largestFraction(double fraction) {
        double rank = _tickDurations.size() * fraction;
        auto k = std::min(size_t(rank), _tickDurations.size() - 1);
        double frac = rank - double(k);
        auto kth = _tickDurations.begin() + k;
        std::nth_element(_tickDurations.begin(), kth, _tickDurations.end(), std::greater{});
        if (kth + 1 == _tickDurations.end()) return *kth;
        // Elements after kth are no larger, so the next rank is their maximum.
        double next = *std::max_element(kth + 1, _tickDurations.end());
        return *kth * (1 - frac) + next * frac;
    }

    std::wstring _label;
    std::vector<double> _tickDurations;
    double _tickStart, _lastTickTime;
    double _logInterval;
};

#endif //TRGKASIO_EVENTPERSECONDCOUNTER_H
