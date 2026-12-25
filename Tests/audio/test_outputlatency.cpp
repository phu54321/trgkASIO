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
#include "stream/OutputLatency.h"
#include "audioOutputs/AudioOutput.h"
#include <spdlog/logger.h>
#include <spdlog/sinks/ostream_sink.h>
#include <sstream>
#include <utility>

namespace {
    class MeasuredOutput : public AudioOutput {
    public:
        MeasuredOutput() : AudioOutput(2, 48000) {}

        std::optional<OutputRing::BufferedBeforeLoad> measurement;

        std::optional<OutputRing::BufferedBeforeLoad> takeBufferedBeforeLoad() override {
            return std::exchange(measurement, std::nullopt);
        }

        int64_t playedSampleCount() const override { return 32; }
        bool started() override { return true; }
        const wchar_t *backendName() const override { return L"test"; }
        size_t deviceBufferFrames() const override { return 64; }
        void pushSamples(const std::vector<std::vector<int32_t>> &, double) override {}
    };
}

TEST_CASE("Output latency samples once per second and reports every ten seconds", "[OutputLatency]") {
    std::ostringstream messages;
    spdlog::logger log("test", std::make_shared<spdlog::sinks::ostream_sink_mt>(messages));
    log.set_level(spdlog::level::trace);
    OutputLatency latency(48000, log, 0);
    MeasuredOutput output;
    output.measurement = OutputRing::BufferedBeforeLoad{0, 0, 96, 240};
    REQUIRE_FALSE(latency.update(&output, 0.9));
    REQUIRE(latency.update(&output, 1) == 96);
    REQUIRE_FALSE(latency.update(&output, 2));
    REQUIRE(messages.str().empty());

    SECTION("the peak spans samples but not reports") {
        output.measurement = OutputRing::BufferedBeforeLoad{0, 0, 48, 96};
        for (int t = 3; t < 10; ++t) latency.update(&output, t);
        REQUIRE(messages.str().empty());
        REQUIRE_FALSE(latency.update(&output, 10));
        REQUIRE(messages.str().find("mean 1.00ms (48 frames), max 5.00ms") != std::string::npos);
        output.measurement = OutputRing::BufferedBeforeLoad{0, 0, 48, 96};
        for (int t = 11; t <= 20; ++t) latency.update(&output, t);
        REQUIRE(messages.str().find("max 2.00ms") != std::string::npos);
    }

    SECTION("a replacement without measurements cannot report the old mean") {
        latency.reset(1024);
        for (int t = 3; t <= 10; ++t) latency.update(&output, t);
        REQUIRE(messages.str().empty());
    }

    SECTION("a replacement starts with a fresh peak and played frame count") {
        for (int t = 3; t <= 9; ++t) latency.update(nullptr, t);
        latency.reset(1024);
        output.measurement = OutputRing::BufferedBeforeLoad{0, 0, 48, 96};
        REQUIRE_FALSE(latency.update(&output, 9.5));
        REQUIRE(latency.update(&output, 10) == 48);
        REQUIRE(messages.str().find("max 2.00ms") != std::string::npos);
        latency.logBufferLatency(output, 1088);
        REQUIRE(messages.str().find("IO buffer latency: 32 frames") != std::string::npos);
    }
}
