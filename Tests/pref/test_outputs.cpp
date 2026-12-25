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
#include "SettingsFile.h"
#include "asio/TrgkASIOImpl.h"
#include "pref/UserPref.h"

using preftest::SettingsFile;

TEST_CASE("A missing main output never promotes the recording output", "[userpref]") {
    SettingsFile file;
    file.write(R"json({"deviceId": ["missing-main-for-test", {"name":"(default device)", "muted":true}]})json");
    REQUIRE_THROWS_WITH(TrgkASIOImpl(nullptr), Catch::Matchers::Contains("Main output not found"));
    file.write(R"({"deviceId":[]})");
    REQUIRE_THROWS_WITH(TrgkASIOImpl(nullptr), Catch::Matchers::Contains("No main output configured"));
}

TEST_CASE("Per-device settings match the ID before the friendly name", "[userpref]") {
    std::map<std::wstring, int> settings{{L"{id}", 1}, {L"Speakers", 2}};
    REQUIRE(*findDeviceSetting(settings, L"{id}", L"Speakers") == 1);
    REQUIRE(*findDeviceSetting(settings, L"{other}", L"Speakers") == 2);
    REQUIRE(findDeviceSetting(settings, L"{other}", L"Headphones") == nullptr);
}

TEST_CASE("An output device is a name or an object", "[userpref]") {
    SettingsFile file;
    file.write(R"({"deviceId": ["Main", {"name": "Speakers", "muted": true}, {"name": "Cable"}],
                   "outputBackendOverride": {"Main": "wdmks"}})");
    auto check = [] {
        auto pref = loadUserPref();
        REQUIRE(pref->deviceIdList == std::vector<std::wstring>{L"Main", L"Speakers", L"Cable"});
        REQUIRE(pref->mutedOutputs == std::set<std::wstring>{L"Speakers"});
        REQUIRE(pref->outputBackendOverride ==
                std::map<std::wstring, OutputBackend>{{L"Main", OutputBackend::WdmKs}});
        return pref;
    };
    saveUserPref(check());
    check();
}
