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
#include "../Source/audioOutputs/OutputRing.h"

namespace {
    const std::vector<std::vector<int32_t>> kBlock{{1, 2, 3, 4}, {5, 6, 7, 8}};

    bool take32(OutputRing &ring, std::vector<int32_t> &out, size_t frames,
                std::optional<double> endpointQueued = std::nullopt, double positionTime = 0) {
        out.assign(frames * 2, 0);
        OutputRing::Destination destination{reinterpret_cast<uint8_t *>(out.data()), frames};
        return ring.take(&destination, 1, 4, endpointQueued, positionTime);
    }
}

TEST_CASE("OutputRing interleaves 32-bit samples", "[outputring]") {
    OutputRing ring(2, 48000, 4, 16);
    REQUIRE(ring.push(kBlock, 0));
    std::vector<int32_t> out;
    REQUIRE(take32(ring, out, 4));
    REQUIRE(out == std::vector<int32_t>{1, 5, 2, 6, 3, 7, 4, 8});
}

TEST_CASE("OutputRing splits a take across destinations", "[outputring]") {
    // As when a take wraps around the end of a cyclic device buffer.
    OutputRing ring(2, 48000, 4, 16);
    REQUIRE(ring.push(kBlock, 0));
    std::vector<int32_t> first(6), second(2);
    OutputRing::Destination destinations[2]{
            {reinterpret_cast<uint8_t *>(first.data()), 3},
            {reinterpret_cast<uint8_t *>(second.data()), 1},
    };
    REQUIRE(ring.take(destinations, 2, 4, std::nullopt, 0));
    REQUIRE(first == std::vector<int32_t>{1, 5, 2, 6, 3, 7});
    REQUIRE(second == std::vector<int32_t>{4, 8});
}

TEST_CASE("OutputRing keeps the top 16 bits for 16-bit output", "[outputring]") {
    OutputRing ring(1, 48000, 2, 8);
    REQUIRE(ring.push({{3 << 16, -(5 << 16)}}, 0));
    std::vector<int16_t> out(2);
    OutputRing::Destination destination{reinterpret_cast<uint8_t *>(out.data()), 2};
    REQUIRE(ring.take(&destination, 1, 2, std::nullopt, 0));
    REQUIRE(out == std::vector<int16_t>{3, -5});
}

TEST_CASE("OutputRing takes all or nothing", "[outputring]") {
    OutputRing ring(2, 48000, 4, 16);
    REQUIRE(ring.push(kBlock, 0));
    std::vector<int32_t> out;
    REQUIRE_FALSE(take32(ring, out, 5));
    // Nothing was consumed.
    REQUIRE(take32(ring, out, 4));
    REQUIRE(out[0] == 1);
}

TEST_CASE("OutputRing refuses a push that would fill it", "[outputring]") {
    OutputRing ring(2, 48000, 4, 8);
    REQUIRE(ring.push(kBlock, 0));
    REQUIRE_FALSE(ring.push(kBlock, 0));
    std::vector<int32_t> out;
    REQUIRE(take32(ring, out, 4));
    REQUIRE(ring.push(kBlock, 0));
}

TEST_CASE("OutputRing reports the fill before each take", "[outputring]") {
    OutputRing ring(2, 48000, 4, 16);
    REQUIRE_FALSE(ring.takeBufferedBeforeLoad());

    REQUIRE(ring.push(kBlock, 0));
    REQUIRE(ring.push(kBlock, 0));
    std::vector<int32_t> out;
    take32(ring, out, 2);   // 8 buffered
    take32(ring, out, 2);   // 6
    take32(ring, out, 10);  // 4, not taken

    auto stats = ring.takeBufferedBeforeLoad();
    REQUIRE(stats);
    REQUIRE(stats->min == 4);
    REQUIRE(stats->mean == Approx(6));
    REQUIRE_FALSE(stats->latencyMean);
    // The statistics start over after each call.
    REQUIRE_FALSE(ring.takeBufferedBeforeLoad());
}

TEST_CASE("OutputRing measures latency from the host's timestamps", "[outputring]") {
    OutputRing ring(2, 1000, 4, 16);
    REQUIRE(ring.push(kBlock, 10.0));
    std::vector<int32_t> out;

    // Frame 0 was stamped at 10.0 and plays after 3 queued frames, measured at 10.5.
    REQUIRE(take32(ring, out, 2, 3.0, 10.5));
    // Frame 2 was stamped at 10.002 and plays right away, measured at 10.6.
    REQUIRE(take32(ring, out, 2, 0.0, 10.6));
    // A take that fails is not a latency sample.
    REQUIRE_FALSE(take32(ring, out, 2, 0.0, 10.7));

    auto stats = ring.takeBufferedBeforeLoad();
    REQUIRE(stats);
    REQUIRE(stats->latencyMean);
    REQUIRE(*stats->latencyMean == Approx((503 + 598) / 2.0));
    REQUIRE(*stats->latencyMax == Approx(598));
}
