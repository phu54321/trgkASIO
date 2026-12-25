#pragma once

#include <spdlog/spdlog.h>
#include <filesystem>
#include <memory>
#include "../utils/accurateTime.h"
#include "../utils/AppException.h"

extern std::unique_ptr<spdlog::logger> mainlog;

enum class LogFile {
    // Starts a new file, after moving the old ones by one number.
    New,
    // Adds to the newest file.
    Append,
};

/** Creates mainlog. Only the first call has an effect. */
void initMainLog(LogFile mode);

/** The file that mainlog writes to. */
std::filesystem::path logFilePath();

/**
 * Renames x.log to x.1.log, x.1.log to x.2.log and so on, keeping `oldLogCount`
 * numbered files. Does nothing while another process has x.log open.
 */
void rotateLogFiles(const std::filesystem::path &logFile, int oldLogCount);

/**
 * While started, mainlog writes from a background thread instead of the
 * calling thread, and flushes every second. Calls nest. Must be stopped
 * before DLL unload.
 */
void startBackgroundLogging();

void stopBackgroundLogging();

struct BackgroundLogging {
    BackgroundLogging() { startBackgroundLogging(); }
    ~BackgroundLogging() { stopBackgroundLogging(); }
    BackgroundLogging(const BackgroundLogging &) = delete;
    BackgroundLogging &operator=(const BackgroundLogging &) = delete;
};

#define runtime_check(expr, msg, ...) \
    if (!(expr)) {                  \
        auto s = fmt::format(msg, __VA_ARGS__); \
        throw AppException(s); \
    }
