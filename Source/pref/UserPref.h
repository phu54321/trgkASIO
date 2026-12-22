// Copyright (C) 2023 Hyun Woo Park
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



#ifndef TRGKASIO_USERPREF_H
#define TRGKASIO_USERPREF_H

#include <string>
#include <vector>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <Windows.h>
#include <spdlog/spdlog.h>
#include "../utils/Hotkey.h"
#include "../utils/w32StringGetter.h"

// Valid range for UserPref::channelCount. The upper bound keeps the WASAPI
// channel mask `(1 << channelCount) - 1` well-defined and matches 7.1 layouts.
constexpr int kMinChannelCount = 1;
constexpr int kMaxChannelCount = 8;

inline bool isValidChannelCount(int channelCount) {
    return kMinChannelCount <= channelCount && channelCount <= kMaxChannelCount;
}

// Old log files to keep, besides the newest one.
constexpr int kMaxOldLogCount = 99;

inline bool isValidOldLogCount(int oldLogCount) {
    return 0 <= oldLogCount && oldLogCount <= kMaxOldLogCount;
}

// Percent of the captured amplitude.
constexpr int kMaxLoopbackVolume = 100;

inline bool isValidLoopbackVolume(int loopbackVolume) {
    return 0 <= loopbackVolume && loopbackVolume <= kMaxLoopbackVolume;
}

// A device with no entry tries WaveRT, then WASAPI exclusive, then KS streaming.
enum class OutputBackend {
    // WASAPI exclusive mode only.
    WASAPI,
    // Kernel streaming, through WaveRT and then standard streaming.
    WdmKs,
};

const char *outputBackendName(OutputBackend backend);

std::optional<OutputBackend> outputBackendFromName(const std::string &name);

/** "auto", "ko" or "en". */
const char *uiLanguageName(UiLanguage language);

std::optional<UiLanguage> uiLanguageFromName(const std::string &name);

struct UserPref {
    // Language of the settings window and the tray menu.
    UiLanguage language = UiLanguage::Auto;

    int channelCount = 2;
    spdlog::level::level_enum logLevel = spdlog::level::info;
    int oldLogCount = 5;

    // additional inputs
    std::wstring loopbackInputDevice;
    bool autoChangeOutputToLoopback = false;
    int loopbackVolume = 100;

    // audio outputs
    std::vector<std::wstring> deviceIdList;
    // Outputs after the first to mute while they play, as in deviceIdList. Programs
    // that capture the device still get the sound.
    std::set<std::wstring> mutedOutputs;
    // Per-device settings, keyed by device ID or friendly name; see findDeviceSetting().
    // Devices not listed use WASAPI. Only the main output uses it.
    std::map<std::wstring, OutputBackend> outputBackend;

    // Reopens the output devices.
    Hotkey resetHotkey;
};

/** Looks up a per-device setting by the device ID, then by its friendly name. */
template<typename T>
const T *findDeviceSetting(const std::map<std::wstring, T> &settings,
                           const std::wstring &deviceId, const std::wstring &friendlyName) {
    auto it = settings.find(deviceId);
    if (it == settings.end()) it = settings.find(friendlyName);
    return it == settings.end() ? nullptr : &it->second;
}

using UserPrefPtr = std::shared_ptr<UserPref>;
using UserPrefSnapshot = std::shared_ptr<const UserPref>;

UserPrefPtr loadUserPref(LPCTSTR loadRelPath = TEXT("trgkASIO.json"));

/** Throws on serialization or file errors, leaving the previous settings intact. */
void saveUserPref(const UserPrefPtr &pref, LPCTSTR saveRelPath = TEXT("trgkASIO.json"));

#endif //TRGKASIO_USERPREF_H
