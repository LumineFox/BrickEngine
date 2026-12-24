// CrashReport.h - start crash reporting for a session (see Platform/<OS>/<OS>Crash.cpp)
#pragma once
#include <string>

namespace BE {
namespace CrashReport {
    // stem: "Log/Editor_2026-12-05_16-41-03" (the log file is stem + ".log"). debugger: Linux also runs gdb (every
    // thread's stack, a memory dump) - the editor; a game closes at once instead
    void Install(const std::string& stem, bool debugger = true);
}
}
