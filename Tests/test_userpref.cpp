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
#include "../Source/pref/UserPref.h"

TEST_CASE("Output backend names round trip", "[userpref]") {
    for (auto backend: {OutputBackend::WASAPI, OutputBackend::WdmKs}) {
        REQUIRE(outputBackendFromName(outputBackendName(backend)) == backend);
    }
    REQUIRE(std::string(outputBackendName(OutputBackend::WdmKs)) == "wdmks");
    REQUIRE_FALSE(outputBackendFromName("wdmks-direct"));
    REQUIRE_FALSE(outputBackendFromName(""));
}

TEST_CASE("Language names round trip", "[userpref]") {
    for (auto language: {UiLanguage::Auto, UiLanguage::Korean, UiLanguage::English}) {
        REQUIRE(uiLanguageFromName(uiLanguageName(language)) == language);
    }
    REQUIRE_FALSE(uiLanguageFromName("jp"));
}

TEST_CASE("Per-device settings match the ID before the friendly name", "[userpref]") {
    std::map<std::wstring, int> settings{{L"{id}", 1}, {L"Speakers", 2}};
    REQUIRE(*findDeviceSetting(settings, L"{id}", L"Speakers") == 1);
    REQUIRE(*findDeviceSetting(settings, L"{other}", L"Speakers") == 2);
    REQUIRE(findDeviceSetting(settings, L"{other}", L"Headphones") == nullptr);
}
