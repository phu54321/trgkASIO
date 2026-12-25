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


// Drives the settings window through window messages, as a user would. Settings
// are read from and written to a temporary folder, never the user's own file.
//
// The windows run at full speed by default. Use `--pause 250` to follow along.

#define CATCH_CONFIG_RUNNER
#define CATCH_CONFIG_EXTERNAL_INTERFACES

#include "../catch.hpp"
#include "PrefWindow.h"
#include "utils/homeDirFilePath.h"
#include "logging/logger.h"
#include <thread>
#include <objbase.h>

// Defined by the DLL entry point, which tests don't link.
HINSTANCE g_hInstDLL;

/** Prints each test as it starts, to go with the windows. */
struct TestNamePrinter : Catch::TestEventListenerBase {
    using TestEventListenerBase::TestEventListenerBase;

    void testCaseStarting(const Catch::TestCaseInfo &info) override {
        printf("%s\n", info.name.c_str());
        fflush(stdout);
    }
};
CATCH_REGISTER_LISTENER(TestNamePrinter)

int main(int argc, char *argv[]) {
    g_hInstDLL = GetModuleHandle(nullptr);

    // A modal window that nothing closes would block forever.
    std::thread([] {
        Sleep(60'000);
        fprintf(stderr, "Timed out\n");
        fflush(stderr);
        TerminateProcess(GetCurrentProcess(), 1);
    }).detach();

    auto home = std::filesystem::temp_directory_path() /
                (L"trgkASIO_test_" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::create_directories(home);
    setHomeDirForTest(home.wstring());

    if (FAILED(CoInitialize(nullptr))) return 1;
    mainlog = std::make_unique<spdlog::logger>("test");
    Catch::Session session;
    session.cli(session.cli() | Catch::clara::Opt(prefgui::g_pauseMs, "ms")["--pause"]("pause at each step (default: 0 ms)"));
    auto result = session.applyCommandLine(argc, argv);
    if (result == 0) result = session.run();
    CoUninitialize();

    std::error_code ignored;
    std::filesystem::remove(home / L"trgkASIO.json", ignored);
    std::filesystem::remove(home, ignored);
    return result;
}
