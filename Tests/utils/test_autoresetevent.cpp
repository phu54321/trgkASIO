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
#include "utils/AutoResetEvent.h"

TEST_CASE("AutoResetEvent coalesces signals before a wait", "[AutoResetEvent]") {
    AutoResetEvent event;
    REQUIRE(event.wait_for(0) == WAIT_TIMEOUT);

    event.signal();
    event.signal();
    REQUIRE(event.wait_for(0) == WAIT_OBJECT_0);
    REQUIRE(event.wait_for(0) == WAIT_TIMEOUT);

    event.signal();
    REQUIRE(WaitForSingleObject(event.handle(), 0) == WAIT_OBJECT_0);
    REQUIRE(event.wait_for(0) == WAIT_TIMEOUT);
}
