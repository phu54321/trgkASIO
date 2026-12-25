// Copyright (C) 2023 Hyun Woo Park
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


#include "logger.h"
#include "../utils/homeDirFilePath.h"
#include "../pref/UserPref.h"
#include "spdlog/sinks/basic_file_sink.h"
#include "spdlog/sinks/msvc_sink.h"
#include "BackgroundLogSink.h"

std::unique_ptr<spdlog::logger> mainlog;
static std::shared_ptr<BackgroundLogSink> backgroundSink;

std::filesystem::path logFilePath() {
    return localAppDataFilePath(TEXT("trgksoft\\trgkASIO\\trgkASIO.log"));
}

void rotateLogFiles(const std::filesystem::path &logFile, int oldLogCount) {
    // Fails if there is no log yet, or if another process is writing to it.
    auto hFile = CreateFileW(logFile.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                             nullptr, OPEN_EXISTING, 0, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return;
    CloseHandle(hFile);

    auto numbered = [&](int number) {
        if (number == 0) return logFile;
        return std::filesystem::path(logFile).replace_extension(std::to_wstring(number) + L".log");
    };
    std::error_code ignored;
    // Up to the maximum, as the count may have been larger before.
    for (int i = oldLogCount; i <= kMaxOldLogCount; i++) std::filesystem::remove(numbered(i), ignored);
    for (int i = oldLogCount - 1; i >= 0; i--) std::filesystem::rename(numbered(i), numbered(i + 1), ignored);
}

static void createMainLog(std::vector<spdlog::sink_ptr> sinks) {
    backgroundSink = std::make_shared<BackgroundLogSink>(std::move(sinks), 8192, std::chrono::seconds(1));
    mainlog = std::make_unique<spdlog::logger>("main_logger", backgroundSink);
    mainlog->set_level(spdlog::level::info);
}

void initMainLog(LogFile mode) {
    static bool inited = false;
    if (inited) return;

    const char *pattern = "[%Y%m%d %H:%M:%S.%f] [%l%$] %v";

    // See https://github.com/gabime/spdlog/issues/2408
    // OutputDebugString is SLOW, so this will only work with debugger attached.
    auto msvc_sink = std::make_shared<spdlog::sinks::msvc_sink_mt>();
    msvc_sink->set_pattern(pattern);
    // Reading the settings logs, and comes before opening the file.
    createMainLog({msvc_sink});

    if (mode == LogFile::New) {
        int oldLogCount = UserPref{}.oldLogCount;
        try {
            oldLogCount = loadUserPref()->oldLogCount;
        } catch (AppException &) {
            // Reported when the driver loads the settings.
        }
        rotateLogFiles(logFilePath(), oldLogCount);
    }

    try {
        auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logFilePath().wstring(), false);
        file_sink->set_pattern(pattern);
        createMainLog({msvc_sink, file_sink});
    } catch (spdlog::spdlog_ex &e) {
        mainlog->error("Cannot open the log file: {}", e.what());
    }

    inited = true;
}

void startBackgroundLogging() {
    if (backgroundSink) backgroundSink->start();
}

void stopBackgroundLogging() {
    if (backgroundSink) backgroundSink->stop();
}
