#pragma once

#include <spdlog/spdlog.h>
#include <memory>
#include "accurateTime.h"
#include "AppException.h"

extern std::unique_ptr<spdlog::logger> mainlog;

void initMainLog();

/**
 * While started, mainlog writes from a background thread instead of the
 * calling thread, and flushes every 5 seconds. Calls nest. Must be stopped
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
