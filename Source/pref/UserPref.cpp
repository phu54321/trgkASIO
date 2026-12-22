// Copyright (C) 2023 Hyunwoo Park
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



#include "UserPref.h"
#include "../utils/json.hpp"
#include "../utils/utf8convert.h"
#include "../utils/homeDirFilePath.h"
#include "../utils/logger.h"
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
        default:
            return "auto";
    }
}

std::optional<UiLanguage> uiLanguageFromName(const std::string &name) {
    for (auto language: {UiLanguage::Auto, UiLanguage::Korean, UiLanguage::English}) {
        if (name == uiLanguageName(language)) return language;
    }
    return std::nullopt;
}

UserPrefPtr loadUserPref(LPCTSTR loadRelPath) {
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

        // additional audio inputs
        ret->loopbackInputDevice = utf8_to_wstring(j.value("loopbackInputDevice", ""));
        ret->autoChangeOutputToLoopback = j.value("autoChangeOutputToLoopback", false);
        ret->loopbackVolume = j.value("loopbackVolume", UserPref{}.loopbackVolume);
        if (!isValidLoopbackVolume(ret->loopbackVolume)) {
            mainlog->warn("loopbackVolume {} is out of range [0, {}]. Falling back to {}",
                          ret->loopbackVolume, kMaxLoopbackVolume, UserPref{}.loopbackVolume);
            ret->loopbackVolume = UserPref{}.loopbackVolume;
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
                ret->deviceIdList.push_back(utf8_to_wstring(item));
            }
        }


        for (const auto &item: j.value("mutedOutputs", json::array())) {
            ret->mutedOutputs.insert(utf8_to_wstring(item));
        }

        if (j.contains("outputBackend")) {
            auto &outputBackend = j["outputBackend"];
            if (!outputBackend.is_object()) {
                throw AppException("outputBackend must be an object");
            }

            for (auto it = outputBackend.begin(); it != outputBackend.end(); ++it) {
                std::string name = it.value();
                auto backend = outputBackendFromName(name);
                if (!backend) {
                    mainlog->warn("Unknown output backend \"{}\" for {}, using wasapi", name, it.key());
                    continue;
                }
                ret->outputBackend.insert(std::make_pair(utf8_to_wstring(it.key()), *backend));
            }
        }

        return ret;
    } catch (json::exception &e) {
        mainlog->error("JSON parse failed: {}", e.what());
        throw AppException("JSON parse failed");
    }
}


void saveUserPref(const UserPrefPtr &pref, LPCTSTR saveRelPath) {
    FILE *fp = homeDirFOpen(saveRelPath, TEXT("w"));
    if (!fp) {
        // use default
        mainlog->error(TEXT("[saveUserPref] homeDirFOpen failed: {}"), saveRelPath);
        return;
    }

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

    {
        j["loopbackInputDevice"] = wstring_to_utf8(pref->loopbackInputDevice);
        j["autoChangeOutputToLoopback"] = pref->autoChangeOutputToLoopback;
        j["loopbackVolume"] = pref->loopbackVolume;
    }

    j["resetHotkey"] = wstring_to_utf8(hotkeyToString(pref->resetHotkey));

    {
        json jDeviceIdList = json::array();
        for (const auto &s: pref->deviceIdList) {
            jDeviceIdList.push_back(wstring_to_utf8(s));
        }
        j["deviceId"] = jDeviceIdList;

        json jMutedOutputs = json::array();
        for (const auto &s: pref->mutedOutputs) {
            jMutedOutputs.push_back(wstring_to_utf8(s));
        }
        j["mutedOutputs"] = jMutedOutputs;

        json jOutputBackend = json::object();
        for (const auto &p: pref->outputBackend) {
            jOutputBackend[wstring_to_utf8(p.first)] = outputBackendName(p.second);
        }
        j["outputBackend"] = jOutputBackend;
    }

    fputs(j.dump(2).c_str(), fp);
    fclose(fp);
}
