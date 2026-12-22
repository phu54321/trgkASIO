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

#include "../catch.hpp"
#include "SettingsFile.h"
#include "pref/UserPref.h"
#include "utils/AppException.h"

using preftest::SettingsFile;

TEST_CASE("Old loopback settings migrate on save", "[userpref]") {
    SettingsFile file;
    file.write(R"({"loopbackInputDevice":"Cable", "autoChangeOutputToLoopback":true, "loopbackVolume":32})");
    auto pref = loadUserPref();
    REQUIRE(pref->loopback.inputDevice == L"Cable");
    REQUIRE(pref->loopback.redirectDefaultOutput);
    REQUIRE(pref->loopback.volume == 32);
    REQUIRE_FALSE(file.read().contains("loopback"));
    saveUserPref(pref);
    auto saved = file.read();
    REQUIRE_FALSE(saved.contains("loopbackInputDevice"));
    REQUIRE_FALSE(saved.contains("autoChangeOutputToLoopback"));
    REQUIRE_FALSE(saved.contains("loopbackVolume"));
    REQUIRE(saved.at("loopback") == nlohmann::json::parse(
            R"({"inputDevice":"Cable", "redirectDefaultOutput":true, "volume":32})"));
    auto reloaded = loadUserPref();
    REQUIRE(reloaded->loopback.inputDevice == L"Cable");
    REQUIRE(reloaded->loopback.redirectDefaultOutput);
    REQUIRE(reloaded->loopback.volume == 32);
}

TEST_CASE("The loopback object takes precedence as a whole", "[userpref]") {
    SettingsFile file;
    file.write(R"({"loopbackInputDevice":"Old", "autoChangeOutputToLoopback":true,
                   "loopbackVolume":75, "loopback":{"volume":0}})");
    auto pref = loadUserPref();
    REQUIRE(pref->loopback.inputDevice.empty());
    REQUIRE_FALSE(pref->loopback.redirectDefaultOutput);
    REQUIRE(pref->loopback.volume == 0);
    file.write(R"({"loopback":{"volume":101}})");
    REQUIRE(loadUserPref()->loopback.volume == 100);
    file.write(R"({"loopbackVolume":-1})");
    REQUIRE(loadUserPref()->loopback.volume == 100);
    file.write(R"({"loopback":false})");
    REQUIRE_THROWS_AS(loadUserPref(), AppException);
}
