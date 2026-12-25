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
#include "stream/PreparedState.h"
#include "logging/logger.h"
#include <algorithm>
#include <cmath>

namespace {
    // ASIO callbacks are plain function pointers, so the fake host lives in a global.
    struct FakeHost {
        PreparedState *state = nullptr;
        int bufferSize = 0;
        ASIOBufferInfo *infos = nullptr;
        int infoCount = 0;
        std::vector<long> switchIndices;
        std::vector<ASIOSamples> positions;    // seen from inside bufferSwitch
        std::vector<ASIOTimeStamp> timeStamps; // seen from inside bufferSwitch
        std::vector<long> messages;
    };
    FakeHost g_host;

    // Fills the half it is handed with (switch number * 100 + channel).
    void fakeBufferSwitch(long index, ASIOBool) {
        g_host.switchIndices.push_back(index);
        ASIOSamples pos{};
        ASIOTimeStamp ts{};
        g_host.state->getSamplePosition(&pos, &ts);
        g_host.positions.push_back(pos);
        g_host.timeStamps.push_back(ts);
        auto value = (int32_t) g_host.switchIndices.size() * 100;
        for (int i = 0; i < g_host.infoCount; i++) {
            auto *buf = static_cast<int32_t *>(g_host.infos[i].buffers[index]);
            std::fill(buf, buf + g_host.bufferSize, value + (int32_t) g_host.infos[i].channelNum);
        }
    }

    void fakeSampleRateDidChange(ASIOSampleRate) {}

    long fakeAsioMessage(long selector, long, void *, double *) {
        g_host.messages.push_back(selector);
        return 0;
    }

    ASIOTime *fakeBufferSwitchTimeInfo(ASIOTime *params, long, ASIOBool) { return params; }

    ASIOCallbacks g_callbacks{fakeBufferSwitch, fakeSampleRateDidChange, fakeAsioMessage,
                              fakeBufferSwitchTimeInfo};

    void resetFakeHost() {
        g_host = FakeHost{};
        // PreparedState logs through mainlog. A logger without sinks drops everything.
        if (!mainlog) mainlog = std::make_unique<spdlog::logger>("test");
    }

    uint64_t toUInt64(unsigned long hi, unsigned long lo) {
        return ((uint64_t) hi << 32) | lo;
    }
}

TEST_CASE("Main output changes never promote extra devices or follow a redirected default", "[preparedstate]") {
    resetFakeHost();
    ComInitializer com;
    auto devices = getIMMDeviceList();
    if (devices.empty()) {
        WARN("No active audio output");
        return;
    }
    auto first = getDeviceId(devices.front());
    auto last = getDeviceId(devices.back());
    MainOutputDevice device(first);
    REQUIRE(getDeviceId(device.resolve({L"(default device)"})) == first);
    REQUIRE(getDeviceId(device.resolve({last})) == last);
    REQUIRE(getDeviceId(device.current()) == last);
    REQUIRE_FALSE(device.resolve({L"missing-test-output", first}));
    REQUIRE_FALSE(device.current());
    REQUIRE(getDeviceId(device.resolve({L""})) == first);
}

TEST_CASE("PreparedState hands out buffers only for the requested channels", "[preparedstate]") {
    resetFakeHost();
    MainOutputDevice device(L"");
    PreparedState state(device, 48000, 4, 4, &g_callbacks);

    for (int ch = 0; ch < 4; ch++) REQUIRE_FALSE(state.isChannelActive(ch));

    // The host asks for 2 of 4 channels. The entries past infoCount must stay untouched.
    ASIOBufferInfo infos[4]{};
    infos[0].channelNum = 3;
    infos[1].channelNum = 1;
    infos[2].channelNum = 99;
    infos[3].channelNum = 99;
    state.InitASIOBufferInfo(infos, 2);

    for (int i = 0; i < 2; i++) {
        REQUIRE(infos[i].buffers[0] != nullptr);
        REQUIRE(infos[i].buffers[1] != nullptr);
        REQUIRE(infos[i].buffers[0] != infos[i].buffers[1]);
    }
    REQUIRE(infos[0].buffers[0] != infos[1].buffers[0]);
    for (int i = 2; i < 4; i++) {
        REQUIRE(infos[i].buffers[0] == nullptr);
        REQUIRE(infos[i].buffers[1] == nullptr);
    }

    REQUIRE_FALSE(state.isChannelActive(0));
    REQUIRE(state.isChannelActive(1));
    REQUIRE_FALSE(state.isChannelActive(2));
    REQUIRE(state.isChannelActive(3));
    REQUIRE_FALSE(state.isChannelActive(-1));
    REQUIRE_FALSE(state.isChannelActive(4));
}

TEST_CASE("PreparedState reads what the host wrote in the latest bufferSwitch", "[preparedstate]") {
    resetFakeHost();
    const int bufferSize = 4;
    MainOutputDevice device(L"");
    PreparedState state(device, 48000, bufferSize, 2, &g_callbacks);
    ASIOBufferInfo infos[2]{};
    infos[0].channelNum = 0;
    infos[1].channelNum = 1;
    state.InitASIOBufferInfo(infos, 2);
    g_host.state = &state;
    g_host.bufferSize = bufferSize;
    g_host.infos = infos;
    g_host.infoCount = 2;

    std::vector<std::vector<int32_t>> out;

    // Before any bufferSwitch the host hasn't written anything.
    state.readBuffer(out);
    REQUIRE(out == std::vector<std::vector<int32_t>>{{0, 0, 0, 0}, {0, 0, 0, 0}});

    state.switchBuffer();
    double filledAt = state.readBuffer(out);
    REQUIRE(out == std::vector<std::vector<int32_t>>{{100, 100, 100, 100}, {101, 101, 101, 101}});
    // The returned time is the bufferSwitch the host filled this buffer in.
    auto stampNs = (double) toUInt64(g_host.timeStamps[0].hi, g_host.timeStamps[0].lo);
    REQUIRE(std::abs(filledAt * 1e9 - stampNs) < 10);

    // Reading again before the next bufferSwitch gives the same block.
    state.readBuffer(out);
    REQUIRE(out == std::vector<std::vector<int32_t>>{{100, 100, 100, 100}, {101, 101, 101, 101}});

    state.switchBuffer();
    state.readBuffer(out);
    REQUIRE(out == std::vector<std::vector<int32_t>>{{200, 200, 200, 200}, {201, 201, 201, 201}});

    // The halves alternate, starting with the one the driver didn't read first.
    REQUIRE(g_host.switchIndices == std::vector<long>{1, 0});
}

TEST_CASE("PreparedState sample position splits into hi and lo past 2^32", "[preparedstate]") {
    resetFakeHost();
    // No channels, so a huge buffer size costs no memory.
    const int bufferSize = 1 << 30;
    MainOutputDevice device(L"");
    PreparedState state(device, 48000, bufferSize, 0, &g_callbacks);
    state.InitASIOBufferInfo(nullptr, 0);
    g_host.state = &state;

    std::vector<std::vector<int32_t>> out;
    auto position = [&] {
        ASIOSamples pos{};
        REQUIRE(state.getSamplePosition(&pos, nullptr) == ASE_OK);
        return pos;
    };

    REQUIRE(toUInt64(position().hi, position().lo) == 0);

    for (int i = 0; i < 3; i++) state.switchBuffer();
    REQUIRE(position().hi == 0);
    REQUIRE(position().lo == 3ul << 30);

    for (int i = 0; i < 2; i++) state.switchBuffer();
    REQUIRE(position().hi == 1);
    REQUIRE(position().lo == 1ul << 30);

    for (int i = 0; i < 3; i++) state.switchBuffer();
    REQUIRE(position().hi == 2);
    REQUIRE(position().lo == 0);

    // Inside bufferSwitch the position doesn't include the buffer being handed out yet.
    REQUIRE(g_host.positions.size() == 8);
    for (size_t i = 0; i < g_host.positions.size(); i++) {
        REQUIRE(toUInt64(g_host.positions[i].hi, g_host.positions[i].lo) == (uint64_t) i * bufferSize);
    }
}

TEST_CASE("PreparedState requestReset asks the host for a reset", "[preparedstate]") {
    resetFakeHost();
    MainOutputDevice device(L"");
    PreparedState state(device, 48000, 4, 2, &g_callbacks);
    state.requestReset();
    REQUIRE(g_host.messages == std::vector<long>{kAsioResetRequest});
}
