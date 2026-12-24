// =============================================================================
//  WindowsCrash.cpp  -  What happens when the engine crashes on Windows.
//
//  Writes, next to the log:
//    Log\Editor_<date>_<time>_crash.txt   exception code + address, what it was doing, the end of the log
//    Log\Editor_<date>_<time>_crash.dmp   minidump: open it in Visual Studio or
//                                         WinDbg to see the call stack + variables
//  The watchdog's freeze report (Core/Watchdog): <session>_freeze.txt + <session>_freeze.dmp - a minidump while the
//  main thread is stuck: every thread's call stack, as it was.
// =============================================================================
#if defined(_WIN32)
#include "Platform/Platform.h"
#include "Core/Watchdog.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <csignal>
#include <cstdio>
#include <string>

namespace BE {
namespace Platform {

namespace {
    wchar_t g_txtPath[1024];
    wchar_t g_dmpPath[1024];
    char    g_logPath[1024];
    volatile LONG g_inHandler = 0;

    // the last few KB of the session log (from the start of a line)
    void CopyLogTail(FILE* out)
    {
        FILE* in = std::fopen(g_logPath, "rb");
        if (!in) return;
        std::fseek(in, 0, SEEK_END);
        long size = std::ftell(in);
        long from = size > 6000 ? size - 6000 : 0;
        std::fseek(in, from, SEEK_SET);
        int c;
        if (from > 0) while ((c = std::fgetc(in)) != EOF && c != '\n') {}
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) std::fwrite(buf, 1, n, out);
        std::fclose(in);
    }

    const char* ExceptionName(DWORD code)
    {
        switch (code) {
            case EXCEPTION_ACCESS_VIOLATION:      return "ACCESS_VIOLATION (bad memory access - null/dangling pointer)";
            case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "ARRAY_BOUNDS_EXCEEDED";
            case EXCEPTION_INT_DIVIDE_BY_ZERO:    return "INT_DIVIDE_BY_ZERO";
            case EXCEPTION_STACK_OVERFLOW:        return "STACK_OVERFLOW (endless recursion?)";
            case EXCEPTION_ILLEGAL_INSTRUCTION:   return "ILLEGAL_INSTRUCTION";
            default:                              return "unknown exception";
        }
    }

    void WriteReport(EXCEPTION_POINTERS* ep, const char* reason)
    {
        if (InterlockedExchange(&g_inHandler, 1)) return;

        HANDLE dump = CreateFileW(g_dmpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        BOOL dumped = FALSE;
        if (dump != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION mei;
            mei.ThreadId = GetCurrentThreadId();
            mei.ExceptionPointers = ep;
            mei.ClientPointers = FALSE;
            MINIDUMP_TYPE type = (MINIDUMP_TYPE)(MiniDumpWithDataSegs | MiniDumpWithThreadInfo |
                                                 MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithUnloadedModules);
            dumped = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump, type,
                                       ep ? &mei : nullptr, nullptr, nullptr);
            CloseHandle(dump);
        }

        FILE* f = _wfopen(g_txtPath, L"w");
        if (f) {
            std::fprintf(f, "==== Brick Engine crash report ====\n");
            if (ep) {
                std::fprintf(f, "Exception:   0x%08lX %s\n", ep->ExceptionRecord->ExceptionCode,
                             ExceptionName(ep->ExceptionRecord->ExceptionCode));
                std::fprintf(f, "Address:     %p\n", ep->ExceptionRecord->ExceptionAddress);
                HMODULE mod = nullptr;
                char modName[MAX_PATH] = "?";
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       (LPCSTR)ep->ExceptionRecord->ExceptionAddress, &mod))
                    GetModuleFileNameA(mod, modName, MAX_PATH);
                std::fprintf(f, "In module:   %s\n", modName);
                std::fprintf(f, "Tip: GameScripts*.dll or Plugins*.dll means the crash is in your project code.\n");
            } else {
                std::fprintf(f, "Reason:      %s\n", reason);
            }
            char step[256];
            Watchdog::Describe(step, sizeof(step));
            std::fprintf(f, "Doing:       %s\n", step);
            std::fprintf(f, "Session log: %s\n", g_logPath);
            std::fprintf(f, "Memory dump: %s\n", dumped ? "written (_crash.dmp) - open in Visual Studio / WinDbg" : "FAILED");
            std::fprintf(f, "\nThe end of the log:\n");
            CopyLogTail(f);
            std::fclose(f);
        }
    }

    LONG WINAPI UnhandledFilter(EXCEPTION_POINTERS* ep)
    {
        WriteReport(ep, nullptr);
        return EXCEPTION_EXECUTE_HANDLER;   // let Windows end the process
    }

    void AbortHandler(int)
    {
        WriteReport(nullptr, "abort() - failed assert or uncaught C++ exception");
        _exit(3);
    }

    void ToWide(const std::string& s, wchar_t* out, int outSize)
    {
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out, outSize);
    }
}

void InstallCrashHandler(const std::string& stem, const std::string& logPath, bool /*debugger: a minidump is small and quick - always*/)
{
    ToWide(stem + "_crash.txt", g_txtPath, 1024);
    ToWide(stem + "_crash.dmp", g_dmpPath, 1024);
    std::snprintf(g_logPath, sizeof(g_logPath), "%s", logPath.c_str());
    SetUnhandledExceptionFilter(UnhandledFilter);
    std::signal(SIGABRT, AbortHandler);
    ULONG stackGuarantee = 64 * 1024;          // room to write the report on stack overflow
    SetThreadStackGuarantee(&stackGuarantee);
}

bool WriteFreezeReport(const std::string& path, const std::string& header, bool everyThread)
{
    if (everyThread) return false;                  // (the first report's minidump has every thread already)
    std::string dmp = path;
    size_t dot = dmp.rfind('.');
    dmp = (dot == std::string::npos ? dmp : dmp.substr(0, dot)) + ".dmp";
    wchar_t wdmp[1024];
    ToWide(dmp, wdmp, 1024);
    BOOL dumped = FALSE;
    HANDLE file = CreateFileW(wdmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        MINIDUMP_TYPE type = (MINIDUMP_TYPE)(MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
        dumped = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type, nullptr, nullptr, nullptr);
        CloseHandle(file);
    }
    wchar_t wtxt[1024];
    ToWide(path, wtxt, 1024);
    FILE* f = _wfopen(wtxt, L"w");
    if (!f) return dumped != FALSE;
    std::fputs(header.c_str(), f);
    std::fprintf(f, "\nEvery thread's call stack: %s\n  open it in Visual Studio or WinDbg (the main thread is the first one)\n",
                 dumped ? dmp.c_str() : "(the minidump couldn't be written)");
    std::fclose(f);
    return true;
}

} // namespace Platform
} // namespace BE
#endif
