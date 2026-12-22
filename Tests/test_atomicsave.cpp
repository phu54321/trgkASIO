// Copyright (C) 2026 Hyunwoo Park
// SPDX-License-Identifier: GPL-3.0-or-later

#include "catch.hpp"
#include "../Source/utils/atomicSave.h"
#include <fstream>

namespace fs = std::filesystem;

TEST_CASE("Only a committed save replaces the file", "[atomicsave]") {
    auto dir = fs::temp_directory_path() / ("trgkASIO_save_" + std::to_string(GetCurrentProcessId()));
    REQUIRE(fs::create_directory(dir));
    struct Cleanup {
        fs::path dir;
        ~Cleanup() {
            std::error_code ignored;
            fs::remove_all(dir, ignored);
        }
    } cleanup{dir};
    auto path = dir / L"설정.json";
    auto read = [&] {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    {
        AtomicSave file(path);
        file.write("old");
        REQUIRE_FALSE(fs::exists(path));
        file.commit();
    }
    REQUIRE(read() == "old");
    SECTION("Replace after writing all bytes") {
        AtomicSave file(path);
        file.write("new");
        file.write(" contents");
        REQUIRE(read() == "old");
        file.commit();
        REQUIRE(read() == "new contents");
    }
    SECTION("Abandon a partial write") {
        {
            AtomicSave file(path);
            file.write("partial");
        }
        REQUIRE(read() == "old");
    }
    SECTION("A sharing violation leaves the original intact") {
        std::ifstream reader(path);
        REQUIRE(reader.is_open());
        {
            AtomicSave file(path);
            file.write("new");
            REQUIRE_THROWS_AS(file.commit(), std::system_error);
        }
        REQUIRE(read() == "old");
    }
    for (const auto &entry : fs::directory_iterator(dir)) REQUIRE(entry.path() == path);
}
