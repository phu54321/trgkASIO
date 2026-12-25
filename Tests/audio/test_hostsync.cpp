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
#include "stream/HostSync.h"
#include "utils/AutoResetEvent.h"

#include <atomic>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

TEST_CASE("HostSync keeps outputReady until it is cleared", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    // Nothing to wait for before the first bufferSwitch.
    REQUIRE(sync.waitOutputReady());
    REQUIRE(sync.waitOutputReady());

    // Hosts may signal from inside bufferSwitch.
    sync.clearOutputReady();
    sync.signalOutputReady();
    REQUIRE(sync.waitOutputReady());
    REQUIRE(sync.waitOutputReady());
}

TEST_CASE("HostSync blocks until outputReady or stop", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    sync.clearOutputReady();

    std::atomic<bool> returned = false;
    bool ready = false;
    std::thread waiter([&] {
        ready = sync.waitOutputReady();
        returned = true;
    });
    std::this_thread::sleep_for(20ms);
    const bool returnedEarly = returned;

    SECTION("outputReady") {
        sync.signalOutputReady();
        waiter.join();
        REQUIRE_FALSE(returnedEarly);
        REQUIRE(ready);
        REQUIRE_FALSE(sync.stopRequested());
    }

    SECTION("stop") {
        sync.signalStop();
        waiter.join();
        REQUIRE_FALSE(returnedEarly);
        REQUIRE_FALSE(ready);
        REQUIRE(sync.stopRequested());
    }
}

TEST_CASE("HostSync stop wins over outputReady and wakes the poll thread", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    sync.signalStop();
    REQUIRE(wakeEvent.wait_for(0) == WAIT_OBJECT_0);
    REQUIRE_FALSE(sync.waitOutputReady());
}
