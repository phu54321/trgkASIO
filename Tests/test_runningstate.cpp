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

#include "catch.hpp"
#include "../Source/RunningState.h"
#include "../Source/DriftController.h"
#include "../Source/MixLevel.h"
#include <cstdint>
#include <limits>

TEST_CASE("Main ring buffer fill target and expected latency", "[runningstate]") {
    // N = 64, M = 144 (3ms at 48kHz): 144 + 64 + (64 - 16) / 2 + 48
    REQUIRE(RunningState::mainRingFillTarget(64, 144, 48000) == Approx(280));
    // 280 + (64 - 16) / 2 + 144
    REQUIRE(RunningState::expectedOutputLatency(64, 144, 144, 48000) == Approx(448));

    // When N divides M, the push/take phase never changes, so there is no phase term.
    REQUIRE(RunningState::mainRingFillTarget(48, 144, 48000) == Approx(144 + 48 + 48));
    REQUIRE(RunningState::expectedOutputLatency(48, 144, 144, 48000) == Approx(240 + 144));
}

TEST_CASE("DriftController follows the measured device rate", "[drift]") {
    DriftController drift;

    // A device playing faster than nominal consumes faster, so poll sooner.
    REQUIRE(drift.update(280, 280, 10.0) == Approx(-10));
    REQUIRE(drift.update(280, 280, -10.0) == Approx(10));
    REQUIRE(drift.ppm() == Approx(10));

    // Too much buffered: poll slower, 2ppm per frame of error.
    REQUIRE(drift.update(290, 280, 0.0) == Approx(20));

    // The fill term is capped at 300ppm, and the total at 500ppm.
    REQUIRE(drift.update(280 + 1000, 280, 0.0) == Approx(300));
    REQUIRE(drift.update(280 - 1000, 280, 0.0) == Approx(-300));
    REQUIRE(drift.update(280 + 1000, 280, -400.0) == Approx(500));
}

TEST_CASE("DriftController falls back to PI control without a device rate", "[drift]") {
    DriftController drift;

    // An error of 10 frames adds 2ppm to the integral each update, plus 20ppm proportional.
    REQUIRE(drift.update(290, 280, std::nullopt) == Approx(22));
    REQUIRE(drift.update(290, 280, std::nullopt) == Approx(24));
    // On target, the integral holds.
    REQUIRE(drift.update(280, 280, std::nullopt) == Approx(4));

    // The integral stops at 500ppm, so it recovers as soon as the error goes away.
    for (int i = 0; i < 1000; i++) drift.update(380, 280, std::nullopt);
    REQUIRE(drift.ppm() == Approx(500));
    REQUIRE(drift.update(280, 280, std::nullopt) == Approx(500));
}

TEST_CASE("DriftController continues from the device rate when the measurement goes away", "[drift]") {
    DriftController drift;
    drift.update(280, 280, 20.0);
    REQUIRE(drift.update(280, 280, std::nullopt) == Approx(-20));
}

TEST_CASE("hostToMixLevel scales full scale to 15/16 of the mix full scale", "[mixlevel]") {
    std::vector<std::vector<int32_t>> buffer{
            {std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min(), 0},
            {1 << 30, -(1 << 30), 256},
    };
    hostToMixLevel(buffer);
    const int32_t mixFull = 1 << 23;
    REQUIRE(buffer[0][0] == mixFull / 16 * 15);
    REQUIRE(buffer[0][1] == -mixFull / 16 * 15);
    REQUIRE(buffer[0][2] == 0);
    REQUIRE(buffer[1][0] == (1 << 22) / 16 * 15);
    REQUIRE(buffer[1][1] == -(1 << 22) / 16 * 15);
    REQUIRE(buffer[1][2] == 1);
}

TEST_CASE("mixToOutputLevel is linear up to 15/16 and compresses beyond", "[mixlevel]") {
    const double outFull = std::numeric_limits<int32_t>::max();
    const int32_t mixFull = 1 << 23;

    SECTION("host samples alone pass through at 15/16 of their level") {
        std::vector<std::vector<int32_t>> buffer{{1 << 30, -(1 << 30), std::numeric_limits<int32_t>::max()}};
        hostToMixLevel(buffer);
        mixToOutputLevel(buffer);
        REQUIRE(buffer[0][0] == Approx((1 << 30) * 15.0 / 16).margin(1));
        REQUIRE(buffer[0][1] == Approx(-(1 << 30) * 15.0 / 16).margin(1));
        REQUIRE(buffer[0][2] == Approx(outFull * 15 / 16).margin(1));
    }

    SECTION("sums past full scale are compressed, not wrapped") {
        std::vector<int32_t> levels{mixFull / 16 * 15, mixFull, 2 * mixFull, 8 * mixFull};
        std::vector<std::vector<int32_t>> buffer{levels};
        std::vector<std::vector<int32_t>> negated{{}};
        for (auto v: levels) negated[0].push_back(-v);
        mixToOutputLevel(buffer);
        mixToOutputLevel(negated);

        for (size_t i = 0; i < levels.size(); i++) {
            REQUIRE(buffer[0][i] >= outFull * 15 / 16 - 1);
            REQUIRE(buffer[0][i] <= outFull);
            REQUIRE(negated[0][i] == Approx(-buffer[0][i]).margin(1));
            if (i > 0) REQUIRE(buffer[0][i] >= buffer[0][i - 1]);
        }
        // Full scale lands inside the compression range; far past it saturates.
        REQUIRE(buffer[0][1] > buffer[0][0]);
        REQUIRE(buffer[0][1] < outFull);
        REQUIRE(buffer[0][3] == std::numeric_limits<int32_t>::max());
    }
}
