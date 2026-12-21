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
#include "../Source/audioOutputs/WaveRT/WaveRTCursor.h"

TEST_CASE("WaveRTCursor unwraps the device position", "[wavert]") {
    WaveRTCursor cursor(192);
    REQUIRE(cursor.updatePosition(96, 96) == 96);
    // Wrapped past the end of the buffer.
    REQUIRE(cursor.updatePosition(48, 144) == 144);
    REQUIRE(cursor.played() == 240);
    // The position didn't move.
    REQUIRE(cursor.updatePosition(48, 10) == 0);
}

TEST_CASE("WaveRTCursor uses the elapsed time when a notification comes late", "[wavert]") {
    WaveRTCursor cursor(192);
    cursor.updatePosition(96, 96);
    // 48 frames further into the buffer, but about one more lap went by.
    REQUIRE(cursor.updatePosition(144, 230) == 48 + 192);
    // Jitter in the expected advance doesn't add a lap.
    REQUIRE(cursor.updatePosition(0, 0) == 48);
}

TEST_CASE("WaveRTCursor fills up to a whole buffer ahead", "[wavert]") {
    WaveRTCursor cursor(192);
    auto fill = cursor.planFill();
    REQUIRE(fill.start == 0);
    REQUIRE(fill.frames == 192);
    REQUIRE(fill.queued == 0);
    REQUIRE_FALSE(fill.resynced);
    cursor.commit(fill);

    cursor.updatePosition(96, 96);
    fill = cursor.planFill();
    REQUIRE(fill.start == 192);
    REQUIRE(fill.frames == 96);
    REQUIRE(fill.queued == 96);
    REQUIRE_FALSE(fill.resynced);
    cursor.commit(fill);
    REQUIRE(cursor.written() == 288);
}

TEST_CASE("WaveRTCursor starts over from the play position after falling behind", "[wavert]") {
    WaveRTCursor cursor(192);
    cursor.commit(cursor.planFill());
    cursor.updatePosition(96, 96 + 192);  // played 288, written 192
    auto fill = cursor.planFill();
    REQUIRE(fill.resynced);
    REQUIRE(fill.start == 288);
    REQUIRE(fill.frames == 192);
    REQUIRE(fill.queued == 0);
}
