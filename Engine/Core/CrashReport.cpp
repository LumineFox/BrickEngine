#include "Core/CrashReport.h"
#include "Core/Log.h"
#include "Platform/Platform.h"
#include <exception>
#include <cstdlib>

namespace BE {
namespace CrashReport {

static void OnTerminate()
{
    // An exception nobody caught: write its message to the log, then abort()
    // so the platform crash handler writes the report + memory dump.
    if (std::exception_ptr ep = std::current_exception()) {
        try { std::rethrow_exception(ep); }
        catch (const std::exception& e) { Log::Error("CRASH: uncaught exception: %s", e.what()); }
        catch (...)                     { Log::Error("CRASH: uncaught unknown exception"); }
    } else {
        Log::Error("CRASH: std::terminate called");
    }
    std::abort();
}

void Install(const std::string& stem, bool debugger)
{
    std::set_terminate(OnTerminate);
    Platform::InstallCrashHandler(stem, stem + ".log", debugger);
}

} // namespace CrashReport
} // namespace BE
