// Copyright (C) 2026 Hyunwoo Park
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

#include "catch.hpp"
#include "../Source/RunningState.h"
#include "../Source/MixLevel.h"
#include "../Source/audioInputs/wasapiOutputLoopback/OutputRedirect.h"
#include "../Source/audioInputs/wasapiOutputLoopback/CapturePacket.h"
#include <cstdint>
#include <limits>

TEST_CASE("A missing Windows default output has no device ID", "[loopback]") {
    REQUIRE(getDeviceId(nullptr).empty());
}

TEST_CASE("A redirect can close before the main output starts", "[loopback]") {
    // Without a start signal the worker must exit without touching either device.
    REQUIRE_NOTHROW(OutputRedirect(nullptr, nullptr, [] { return false; }));
}

TEST_CASE("Loopback copies and releases only acquired packets", "[loopback]") {
    struct Capture {
        HRESULT readResult = S_OK;
        HRESULT releaseResult = S_OK;
        DWORD packetFlags = AUDCLNT_BUFFERFLAGS_SILENT;
        int releases = 0;

        HRESULT GetBuffer(BYTE **, UINT32 *frames, DWORD *flags, UINT64 *, UINT64 *) {
            *frames = 32;
            *flags = packetFlags;
            return readResult;
        }
        HRESULT ReleaseBuffer(UINT32 frames) {
            REQUIRE(frames == 32);
            ++releases;
            return releaseResult;
        }
    } capture;
    int copies = 0;
    auto copy = [&](BYTE *data, UINT32 frames, DWORD flags) {
        REQUIRE(data == nullptr);
        REQUIRE(frames == 32);
        REQUIRE(flags == AUDCLNT_BUFFERFLAGS_SILENT);
        REQUIRE(capture.releases == 0);
        ++copies;
    };
    SECTION("An empty queue can be polled again") {
        capture.readResult = AUDCLNT_S_BUFFER_EMPTY;
        REQUIRE(readCapturePacket(capture, copy) == AUDCLNT_S_BUFFER_EMPTY);
        REQUIRE(copies == 0);
        REQUIRE(capture.releases == 0);
        capture.readResult = S_OK;
        REQUIRE(readCapturePacket(capture, copy) == S_OK);
        REQUIRE(copies == 1);
        REQUIRE(capture.releases == 1);
    }
    SECTION("Device removed before the read") {
        capture.readResult = AUDCLNT_E_DEVICE_INVALIDATED;
        REQUIRE(readCapturePacket(capture, copy) == AUDCLNT_E_DEVICE_INVALIDATED);
        REQUIRE(copies == 0);
        REQUIRE(capture.releases == 0);
    }
    SECTION("A missing data pointer only represents silence with the silent flag") {
        capture.packetFlags = 0;
        REQUIRE(readCapturePacket(capture, copy) == E_UNEXPECTED);
        REQUIRE(copies == 0);
        REQUIRE(capture.releases == 1);
    }
    SECTION("Device removed before release") {
        capture.releaseResult = AUDCLNT_E_DEVICE_INVALIDATED;
        REQUIRE(readCapturePacket(capture, copy) == AUDCLNT_E_DEVICE_INVALIDATED);
        REQUIRE(copies == 1);
        REQUIRE(capture.releases == 1);
    }
}

TEST_CASE("hostToMixLevel scales full scale to 15/16 of the mix full scale", "[mixlevel]") {
    std::vector<std::vector<int32_t>> buffer{
            {std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min(), 0},
            {1 << 30, -(1 << 30), 256},
    };
    hostToMixLevel(buffer);
    const int32_t mixFull = 1 << 23;
    REQUIRE(buffer[0][0] == mixFull / 16 * 15);
    REQUIRE(buffer[0][1] == -mixFull / 16 * 15);
    REQUIRE(buffer[0][2] == 0);
    REQUIRE(buffer[1][0] == (1 << 22) / 16 * 15);
    REQUIRE(buffer[1][1] == -(1 << 22) / 16 * 15);
    REQUIRE(buffer[1][2] == 1);
}

TEST_CASE("mixToOutputLevel is linear up to 15/16 and compresses beyond", "[mixlevel]") {
    const double outFull = std::numeric_limits<int32_t>::max();
    const int32_t mixFull = 1 << 23;

    SECTION("host samples alone pass through at 15/16 of their level") {
        std::vector<std::vector<int32_t>> buffer{{1 << 30, -(1 << 30), std::numeric_limits<int32_t>::max()}};
        hostToMixLevel(buffer);
        mixToOutputLevel(buffer);
        REQUIRE(buffer[0][0] == Approx((1 << 30) * 15.0 / 16).margin(1));
        REQUIRE(buffer[0][1] == Approx(-(1 << 30) * 15.0 / 16).margin(1));
        REQUIRE(buffer[0][2] == Approx(outFull * 15 / 16).margin(1));
    }

    SECTION("sums past full scale are compressed, not wrapped") {
        std::vector<int32_t> levels{mixFull / 16 * 15, mixFull, 2 * mixFull, 8 * mixFull};
        std::vector<std::vector<int32_t>> buffer{levels};
        std::vector<std::vector<int32_t>> negated{{}};
        for (auto v: levels) negated[0].push_back(-v);
        mixToOutputLevel(buffer);
        mixToOutputLevel(negated);

        for (size_t i = 0; i < levels.size(); i++) {
            REQUIRE(buffer[0][i] >= outFull * 15 / 16 - 1);
            REQUIRE(buffer[0][i] <= outFull);
            REQUIRE(negated[0][i] == Approx(-buffer[0][i]).margin(1));
            if (i > 0) REQUIRE(buffer[0][i] >= buffer[0][i - 1]);
        }
        // Full scale lands inside the compression range; far past it saturates.
        REQUIRE(buffer[0][1] > buffer[0][0]);
        REQUIRE(buffer[0][1] < outFull);
        REQUIRE(buffer[0][3] == std::numeric_limits<int32_t>::max());
    }
}
