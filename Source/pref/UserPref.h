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
#include <memory>
#include <optional>
#include <Windows.h>
#include <spdlog/spdlog.h>
#include "../utils/Hotkey.h"

// Valid range for UserPref::channelCount. The upper bound keeps the WASAPI
// channel mask `(1 << channelCount) - 1` well-defined and matches 7.1 layouts.
constexpr int kMinChannelCount = 1;
constexpr int kMaxChannelCount = 8;

inline bool isValidChannelCount(int channelCount) {
    return kMinChannelCount <= channelCount && channelCount <= kMaxChannelCount;
}

enum class OutputBackend {
    WASAPI,
    // WaveRT cyclic buffer, fed from the ring buffer at each notification.
    WaveRT,
    // WaveRT cyclic buffer of twice the ASIO buffer, whose notifications drive
    // the host's callbacks with no ring buffer in between.
    WaveRTDirect,
};

const char *outputBackendName(OutputBackend backend);

std::optional<OutputBackend> outputBackendFromName(const std::string &name);

struct UserPref {
    int channelCount = 2;
    spdlog::level::level_enum logLevel = spdlog::level::info;

    // additional inputs
    double clapGain = 0;
    std::wstring loopbackInputDevice;
    bool autoChangeOutputToLoopback = false;

    // audio outputs
    std::vector<std::wstring> deviceIdList;
    // Per-device settings, keyed by device ID or friendly name; see findDeviceSetting().
    // Buffer length in 100ns units: the buffer event period for WASAPI exclusive,
    // the cyclic buffer for WaveRT. Unused for WaveRTDirect.
    std::map<std::wstring, int> durationOverride;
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

UserPrefPtr loadUserPref(LPCTSTR loadRelPath = TEXT("trgkASIO.json"));

void saveUserPref(const UserPrefPtr &pref, LPCTSTR saveRelPath = TEXT("trgkASIO.json"));

#endif //TRGKASIO_USERPREF_H
