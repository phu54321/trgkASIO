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

#include "catch.hpp"
#include "stream/PollClock.h"

TEST_CASE("Poll timer starts immediately and keeps its cadence after jitter", "[PollClock]") {
    PollClock clock(1, 0.005);
    REQUIRE(clock.shouldPoll());
    clock.pollStarted();
    clock.checkTimer(1.004);
    REQUIRE_FALSE(clock.shouldPoll());
    clock.checkTimer(1.006);
    REQUIRE(clock.shouldPoll());
    REQUIRE(clock.nextPollTime() == Approx(1.010));
    clock.pollStarted();
    clock.checkTimer(clock.nextPollTime());
    REQUIRE(clock.shouldPoll());
}

TEST_CASE("Missing output events start timer fallback until the output returns", "[PollClock]") {
    PollClock clock(0, 0.005);
    clock.pollStarted();
    REQUIRE(clock.outputDeadline() == Approx(0.013));
    REQUIRE(clock.checkOutputTimeout(0.012) == 0);
    REQUIRE_FALSE(clock.shouldPoll());
    REQUIRE_FALSE(clock.stalled());

    REQUIRE(clock.checkOutputTimeout(clock.outputDeadline()) == Approx(0.013));
    REQUIRE(clock.stalled());
    REQUIRE(clock.shouldPoll());
    clock.pollStarted();
    REQUIRE(clock.outputDeadline() == Approx(0.018));
    REQUIRE(clock.checkOutputTimeout(clock.outputDeadline()) == 0);
    REQUIRE(clock.shouldPoll());

    SECTION("a real event triggers a callback and reanchors the deadline") {
        clock.pollStarted();
        clock.outputEvent(0.020, true);
        REQUIRE(clock.shouldPoll());
        REQUIRE_FALSE(clock.stalled());
        REQUIRE(clock.outputDeadline() == Approx(0.033));
    }
    SECTION("a spurious event restarts the wait without a callback") {
        clock.pollStarted();
        clock.outputEvent(0.020, false);
        REQUIRE_FALSE(clock.shouldPoll());
        REQUIRE_FALSE(clock.stalled());
        REQUIRE(clock.outputDeadline() == Approx(0.033));
    }
    SECTION("reset preserves pending work and gives the new device the full grace period") {
        clock.resetOutput();
        REQUIRE_FALSE(clock.stalled());
        REQUIRE(clock.shouldPoll());
        REQUIRE(clock.outputDeadline() == Approx(0.031));
        clock.pollStarted();
        clock.checkTimer(clock.nextPollTime());
        REQUIRE(clock.shouldPoll());
    }
}

TEST_CASE("Long stops leave at most 100 ms of callbacks to catch up", "[PollClock]") {
    // Regression for 7d0048a. Keep time fixed to count immediately due callbacks.
    for (bool fallback : {false, true}) {
        CAPTURE(fallback);
        PollClock clock(0, 0.010);
        clock.pollStarted();
        if (fallback) {
            clock.checkOutputTimeout(0.020);
            clock.pollStarted();
        }

        int callbacks = 0;
        for (; callbacks < 12; ++callbacks) {
            if (fallback) clock.checkOutputTimeout(3600);
            else clock.checkTimer(3600);
            if (!clock.shouldPoll()) break;
            if (callbacks == 0) REQUIRE(clock.nextPollTime() == Approx(3599.910));
            clock.pollStarted();
        }
        REQUIRE(callbacks <= 11);
        REQUIRE(clock.nextPollTime() > 3600);
    }
}
