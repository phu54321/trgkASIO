// Copyright (C) 2023 Hyunwoo Park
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



#include "UserPref.h"
#include "../utils/atomicSave.h"
#include "../lib/json.hpp"
#include "../utils/utf8convert.h"
#include "../utils/homeDirFilePath.h"
#include "../logging/logger.h"
#include <spdlog/spdlog.h>
#include <cstdio>
#include <memory>

using json = nlohmann::json;

const wchar_t *defaultDevices[] = {
        L"(default device)"
};

const char *outputBackendName(OutputBackend backend) {
    switch (backend) {
        case OutputBackend::WdmKs:
            return "wdmks";
        default:
            return "wasapi";
    }
}

std::optional<OutputBackend> outputBackendFromName(const std::string &name) {
    for (auto backend: {OutputBackend::WASAPI, OutputBackend::WdmKs}) {
        if (name == outputBackendName(backend)) return backend;
    }
    return std::nullopt;
}

const char *uiLanguageName(UiLanguage language) {
    switch (language) {
        case UiLanguage::Korean:
            return "ko";
        case UiLanguage::English:
            return "en";
        case UiLanguage::Japanese:
            return "ja";
        default:
            return "auto";
    }
}

std::optional<UiLanguage> uiLanguageFromName(const std::string &name) {
    for (auto language: {UiLanguage::Auto, UiLanguage::Korean, UiLanguage::English, UiLanguage::Japanese}) {
        if (name == uiLanguageName(language)) return language;
    }
    return std::nullopt;
}

std::shared_ptr<UserPref> loadUserPref(LPCTSTR loadRelPath) {
    std::unique_ptr<FILE, decltype(&fclose)> fp(homeDirFOpen(loadRelPath, TEXT("r")), &fclose);
    auto ret = std::make_shared<UserPref>();
    if (!fp) {
        // use default
        mainlog->info("trgkASIO.json not found. Using default settings");
        for (const wchar_t *device: defaultDevices) {
            ret->deviceIdList.emplace_back(device);
        }

        return ret;
    }

    try {
        auto j = json::parse(fp.get());

        auto languageName = j.value("language", "auto");
        if (auto language = uiLanguageFromName(languageName)) {
            ret->language = *language;
        } else {
            mainlog->warn("Unknown language \"{}\", using auto", languageName);
        }

        ret->channelCount = j.value("channelCount", 2);
        if (!isValidChannelCount(ret->channelCount)) {
            mainlog->warn("channelCount {} is out of range [{}, {}]. Falling back to 2",
                          ret->channelCount, kMinChannelCount, kMaxChannelCount);
            ret->channelCount = 2;
        }

        // Note:: Declare default log level on logger.cpp
        auto logLevel = j.value("logLevel", "");
        if (logLevel == "trace") ret->logLevel = spdlog::level::trace;
        if (logLevel == "debug") ret->logLevel = spdlog::level::debug;
        if (logLevel == "info") ret->logLevel = spdlog::level::info;
        if (logLevel == "warn") ret->logLevel = spdlog::level::warn;
        if (logLevel == "error") ret->logLevel = spdlog::level::err;

        ret->oldLogCount = j.value("oldLogCount", UserPref{}.oldLogCount);
        if (!isValidOldLogCount(ret->oldLogCount)) {
            mainlog->warn("oldLogCount {} is out of range [0, {}]. Falling back to {}",
                          ret->oldLogCount, kMaxOldLogCount, UserPref{}.oldLogCount);
            ret->oldLogCount = UserPref{}.oldLogCount;
        }

        auto &loopback = ret->loopback;
        if (j.contains("loopback")) {
            const auto &settings = j.at("loopback");
            if (!settings.is_object()) throw AppException("loopback must be an object");
            loopback.inputDevice = utf8_to_wstring(settings.value("inputDevice", ""));
            loopback.redirectDefaultOutput = settings.value("redirectDefaultOutput", false);
            loopback.volume = settings.value("volume", loopback.volume);
        } else {
            // Older versions stored all three settings at the top level.
            loopback.inputDevice = utf8_to_wstring(j.value("loopbackInputDevice", ""));
            loopback.redirectDefaultOutput = j.value("autoChangeOutputToLoopback", false);
            loopback.volume = j.value("loopbackVolume", loopback.volume);
        }
        if (!isValidLoopbackVolume(loopback.volume)) {
            mainlog->warn("loopback.volume {} is out of range [0, {}]. Falling back to {}",
                          loopback.volume, kMaxLoopbackVolume, LoopbackPref{}.volume);
            loopback.volume = LoopbackPref{}.volume;
        }

        auto resetHotkeyString = utf8_to_wstring(j.value("resetHotkey", ""));
        if (auto resetHotkey = parseHotkey(resetHotkeyString)) {
            ret->resetHotkey = *resetHotkey;
        } else {
            mainlog->warn(L"Invalid resetHotkey '{}'. Ignoring.", resetHotkeyString);
        }

        // audio outputs
        if (!j.contains("deviceId")) {
            for (const wchar_t *device: defaultDevices) {
                ret->deviceIdList.emplace_back(device);
            }
        } else if (j["deviceId"].is_string()) {
            ret->deviceIdList.push_back(utf8_to_wstring(j.value("deviceId", "")));
        } else if (j["deviceId"].is_array()) {
            for (const auto &item: j["deviceId"]) {
                // A device is its name, or an object with its name and settings.
                auto name = utf8_to_wstring(item.is_object() ? item.at("name") : item);
                ret->deviceIdList.push_back(name);
                if (item.is_object() && item.value("muted", false)) ret->mutedOutputs.insert(name);
            }
        }

        if (j.contains("outputBackendOverride")) {
            auto &outputBackendOverride = j["outputBackendOverride"];
            if (!outputBackendOverride.is_object()) {
                throw AppException("outputBackendOverride must be an object");
            }

            for (auto it = outputBackendOverride.begin(); it != outputBackendOverride.end(); ++it) {
                std::string name = it.value();
                auto backend = outputBackendFromName(name);
                if (!backend) {
                    mainlog->warn("Unknown output backend \"{}\" for {}, using auto selection", name, it.key());
                    continue;
                }
                ret->outputBackendOverride.insert(std::make_pair(utf8_to_wstring(it.key()), *backend));
            }
        }

        return ret;
    } catch (json::exception &e) {
        mainlog->error("JSON parse failed: {}", e.what());
        throw AppException("JSON parse failed");
    }
}


void saveUserPref(const std::shared_ptr<UserPref> &pref, LPCTSTR saveRelPath) {
    json j;

    j["language"] = uiLanguageName(pref->language);
    j["channelCount"] = pref->channelCount;
    switch (pref->logLevel) {
        case spdlog::level::trace:
            j["logLevel"] = "trace";
            break;
        case spdlog::level::debug:
            j["logLevel"] = "debug";
            break;
        case spdlog::level::info:
            j["logLevel"] = "info";
            break;
        case spdlog::level::warn:
            j["logLevel"] = "warn";
            break;
        case spdlog::level::err:
            j["logLevel"] = "error";
            break;
        default:;
    }
    j["oldLogCount"] = pref->oldLogCount;

    j["loopback"] = {
            {"inputDevice", wstring_to_utf8(pref->loopback.inputDevice)},
            {"redirectDefaultOutput", pref->loopback.redirectDefaultOutput},
            {"volume", pref->loopback.volume}
    };

    j["resetHotkey"] = wstring_to_utf8(hotkeyToString(pref->resetHotkey));

    {
        json jDeviceIdList = json::array();
        for (const auto &s: pref->deviceIdList) {
            auto name = wstring_to_utf8(s);
            if (pref->mutedOutputs.count(s)) jDeviceIdList.push_back({{"name", name}, {"muted", true}});
            else jDeviceIdList.push_back(name);
        }
        j["deviceId"] = jDeviceIdList;

        json jOutputBackend = json::object();
        for (const auto &p: pref->outputBackendOverride) {
            jOutputBackend[wstring_to_utf8(p.first)] = outputBackendName(p.second);
        }
        j["outputBackendOverride"] = jOutputBackend;
    }

    AtomicSave file(homeDirFilePath(saveRelPath));
    file.write(j.dump(2));
    file.commit();
}
