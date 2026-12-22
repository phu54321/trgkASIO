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
#include "audioInputs/wasapiOutputLoopback/OutputRedirect.h"
#include "audioInputs/wasapiOutputLoopback/CapturePacket.h"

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
