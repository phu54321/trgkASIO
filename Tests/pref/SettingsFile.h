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

#pragma once

#include "utils/homeDirFilePath.h"
#include "lib/json.hpp"
#include "logging/logger.h"
#include <filesystem>
#include <fstream>

namespace preftest {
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
