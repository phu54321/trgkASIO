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
#include "../Source/TrgkASIOImpl.h"
#include "../Source/utils/homeDirFilePath.h"
#include "../Source/utils/json.hpp"
#include <filesystem>
#include <fstream>

namespace {
    /** Keeps the settings file in a temporary folder. */
    class SettingsFile {
    public:
        SettingsFile() {
            if (!mainlog) mainlog = std::make_unique<spdlog::logger>("test");
            std::filesystem::create_directories(_home);
            setHomeDirForTest(_home.wstring());
        }

        ~SettingsFile() {
            setHomeDirForTest(L"");
            std::error_code ignored;
            std::filesystem::remove(_home / "trgkASIO.json", ignored);
            std::filesystem::remove(_home, ignored);
        }

        void write(const std::string &json) const {
            std::ofstream(_home / "trgkASIO.json", std::ios::binary) << json;
        }

        nlohmann::json read() const {
            return nlohmann::json::parse(std::ifstream(_home / "trgkASIO.json"));
        }

    private:
        std::filesystem::path _home = std::filesystem::temp_directory_path() /
                                      ("trgkASIO_pref_" + std::to_string(GetCurrentProcessId()));
    };
}

TEST_CASE("A missing main output never promotes the recording output", "[userpref]") {
    SettingsFile file;
    file.write(R"json({"deviceId": ["missing-main-for-test", {"name":"(default device)", "muted":true}]})json");
    REQUIRE_THROWS_WITH(TrgkASIOImpl(nullptr), Catch::Matchers::Contains("Main output not found"));
    file.write(R"({"deviceId":[]})");
    REQUIRE_THROWS_WITH(TrgkASIOImpl(nullptr), Catch::Matchers::Contains("No main output configured"));
}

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
