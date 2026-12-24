// =============================================================================
//  LinuxCrash.cpp  -  What happens when the engine crashes (or freezes) on Linux.
//
//  On SIGSEGV / SIGABRT / SIGFPE / SIGILL / SIGBUS we write, next to the log:
//    Log/<session>_crash.txt    the signal, what it was doing (Watchdog step), this thread's backtrace, the end of
//                               the log, loaded libraries; the editor (with gdb installed): every thread's stack
//    Log/<session>_crash.core   the editor only: a full memory dump (needs gdb), given at most 30 s to write
//  Then the program ends at once. Games never run gdb: a memory dump with a GPU driver loaded can be gigabytes and
//  take minutes (the window hanging "not responding" all that time), a sandboxed game can't be read by gdb anyway,
//  and gdb gets stuck on a game's plugins (they're loaded from memory: /proc/self/fd/N means its own files to gdb).
//
//  The watchdog (Core/Watchdog) calls WriteFreezeReport when the main loop stops: the main thread's stack (a signal
//  makes it write its own backtrace); in the editor, later, every thread's through gdb.
//
//  Open a dump with:   gdb <engine>/BrickEditor Log/<name>_crash.core    then type "bt".
//
//  Code in a signal handler must be very careful (no malloc, no locks), so every path and string is prepared
//  in advance when the handler is installed.
// =============================================================================
#if defined(__linux__)
#include "Platform/Platform.h"
#include "Core/Watchdog.h"
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <string>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ucontext.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <sys/resource.h>

namespace BE {
namespace Platform {

namespace {
    char g_txtPath[1024];
    char g_corePath[1024];
    char g_logPath[1024];
    char g_gdbPath[512];
    char g_coreCommand[1200];     // "generate-core-file <path>"
    char g_pidText[32];
    char g_homeEnv[600] = "HOME=/";
    bool g_haveGdb = false;
    bool g_debugger = true;       // the editor: gdb for every thread's stack + the memory dump
    volatile sig_atomic_t g_inHandler = 0;
    std::string g_altStack;
    // gdb: no init files (fast, and nothing from the project folder runs), no debuginfod downloads
    const char* g_btArgs[16];
    const char* g_coreArgs[16];
    const char* g_gdbEnv[] = { "PATH=/usr/bin:/bin", g_homeEnv, "LANG=C", nullptr };
    // the freeze report: the main thread writes its own stack when this signal comes
    pthread_t g_mainThread {};
    bool g_haveMainThread = false;
    int g_stackSignal = 0;
    std::atomic<int> g_stackFd { -1 };
    std::atomic<int> g_stackDone { 0 };

    void Write(int fd, const char* s)  { if (s) { ssize_t r = write(fd, s, strlen(s)); (void)r; } }

    void WriteHex(int fd, unsigned long v)
    {
        char buf[19] = "0x0000000000000000";
        for (int i = 17; i >= 2; --i) { int d = (int)(v & 0xF); buf[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v >>= 4; }
        Write(fd, buf);
    }

    void WriteDec(int fd, long v)
    {
        char buf[24]; int i = 22; buf[23] = '\0';
        bool neg = v < 0; if (neg) v = -v;
        do { buf[i--] = (char)('0' + v % 10); v /= 10; } while (v && i > 0);
        if (neg) buf[i--] = '-';
        Write(fd, buf + i + 1);
    }

    const char* SignalName(int sig)
    {
        switch (sig) {
            case SIGSEGV: return "SIGSEGV (bad memory access - null/dangling pointer, out of bounds)";
            case SIGABRT: return "SIGABRT (abort - failed assert or check (e.g. a vector index out of range), or an uncaught C++ exception)";
            case SIGFPE:  return "SIGFPE (math error - e.g. integer divide by zero)";
            case SIGILL:  return "SIGILL (illegal instruction)";
            case SIGBUS:  return "SIGBUS (bad memory alignment / mapped file gone)";
            default:      return "unknown signal";
        }
    }

    void CopyFile(int outFd, const char* path)
    {
        int in = open(path, O_RDONLY | O_CLOEXEC);
        if (in < 0) return;
        char buf[4096];
        ssize_t n;
        while ((n = read(in, buf, sizeof(buf))) > 0) { ssize_t r = write(outFd, buf, (size_t)n); (void)r; }
        close(in);
    }

    // the last few KB of the session log (from the start of a line)
    void CopyLogTail(int outFd)
    {
        int in = open(g_logPath, O_RDONLY | O_CLOEXEC);
        if (in < 0) return;
        const off_t want = 6000;
        off_t size = lseek(in, 0, SEEK_END);
        off_t from = size > want ? size - want : 0;
        lseek(in, from, SEEK_SET);
        char buf[4096];
        ssize_t n;
        bool skipping = from > 0;                          // (begin at a whole line)
        while ((n = read(in, buf, sizeof(buf))) > 0) {
            ssize_t start = 0;
            if (skipping) {
                while (start < n && buf[start] != '\n') ++start;
                if (start < n) { ++start; skipping = false; } else continue;
            }
            ssize_t r = write(outFd, buf + start, (size_t)(n - start)); (void)r;
        }
        close(in);
    }

    // Runs gdb (its output -> outFd, or nowhere) for at most `seconds`. The time is kept by a separate little process:
    // while gdb reads our stacks it stops this whole program - this thread too - so we couldn't stop it ourselves.
    bool RunGdb(const char* const* argv, int outFd, int seconds)
    {
        if (!g_haveGdb) return false;
        pid_t keeper = fork();
        if (keeper == 0) {
            pid_t child = fork();
            if (child == 0) {
                int devnull = open("/dev/null", O_RDWR);
                if (devnull >= 0) dup2(devnull, 0);            // (nothing to read: gdb can't sit waiting for an answer)
                if (outFd >= 0) { dup2(outFd, 1); dup2(outFd, 2); }   // (its complaints too: why it couldn't, if it can't)
                else if (devnull >= 0) { dup2(devnull, 1); dup2(devnull, 2); }
                umask(077);   // a memory dump holds everything the program had in memory: only you can read it
                execve(g_gdbPath, (char* const*)argv, (char* const*)g_gdbEnv);
                _exit(127);
            }
            if (child < 0) _exit(1);
            for (int i = 0; i < seconds * 20; ++i) {
                int status = 0;
                pid_t r = waitpid(child, &status, WNOHANG);
                if (r == child) _exit(WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1);
                if (r < 0) _exit(1);
                struct timespec ts { 0, 50 * 1000000L };
                nanosleep(&ts, nullptr);
            }
            kill(child, SIGKILL);                              // (a stopped gdb lets go of the program: it carries on)
            waitpid(child, nullptr, 0);
            if (outFd >= 0) Write(outFd, "  (gdb took too long - stopped)\n");
            _exit(2);
        }
        if (keeper < 0) return false;
        int status = 0;
        while (waitpid(keeper, &status, 0) < 0 && errno == EINTR) {}
        return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }

    void Handler(int sig, siginfo_t* info, void* context)
    {
        if (g_inHandler) _exit(128 + sig);   // crashed while handling a crash
        g_inHandler = 1;

        int fd = open(g_txtPath, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);   // only you can read it
        if (fd >= 0) {
            char step[256];
            Watchdog::Describe(step, sizeof(step));
            Write(fd, "==== Brick Engine crash report ====\n");
            Write(fd, "Signal:        "); Write(fd, SignalName(sig)); Write(fd, "\n");
            Write(fd, "Doing:         "); Write(fd, step); Write(fd, "\n");
            Write(fd, "Fault address: "); WriteHex(fd, (unsigned long)(info ? info->si_addr : nullptr)); Write(fd, "\n");
            Write(fd, "Time (unix):   "); WriteDec(fd, (long)time(nullptr)); Write(fd, "\n");
            Write(fd, "Session log:   "); Write(fd, g_logPath); Write(fd, "\n");
#if defined(__x86_64__)
            if (context) {
                ucontext_t* uc = (ucontext_t*)context;
                Write(fd, "\nRegisters:\n  RIP "); WriteHex(fd, (unsigned long)uc->uc_mcontext.gregs[REG_RIP]);
                Write(fd, "  RSP "); WriteHex(fd, (unsigned long)uc->uc_mcontext.gregs[REG_RSP]);
                Write(fd, "  RBP "); WriteHex(fd, (unsigned long)uc->uc_mcontext.gregs[REG_RBP]);
                Write(fd, "\n");
            }
#else
            (void)context;
#endif
            Write(fd, "\nBacktrace (most recent call first):\n");
            void* frames[64];
            int n = backtrace(frames, 64);
            backtrace_symbols_fd(frames, n, fd);
            Write(fd, "\nTip: GameScripts*.so / Plugins*.so - in a built game /proc/self/fd/N - is your project's code; _ZN2BE...\n"
                      "names are engine / plugin functions (c++filt makes them readable).\n");
            Write(fd, "\nThe end of the log:\n");
            CopyLogTail(fd);
            if (g_debugger && g_haveGdb) {
                Write(fd, "\nEvery thread (gdb):\n");
                RunGdb(g_btArgs, fd, 15);
            } else if (g_debugger) {
                Write(fd, "\n(install gdb to get every thread's stack, with function names, in this report)\n");
            }
            if (g_debugger && g_haveGdb) { Write(fd, "\nMemory dump:   "); Write(fd, g_corePath); Write(fd, "\n  open it with: gdb BrickEditor <dump>   then type: bt\n  (your crash is the line just below \"<signal handler called>\")\n"); }
            Write(fd, "\nLoaded libraries / memory map:\n");
            CopyFile(fd, "/proc/self/maps");
            close(fd);
        }
        if (g_debugger) RunGdb(g_coreArgs, -1, 30);
        raise(sig);   // SA_RESETHAND restored the default action: let the OS finish the crash
    }

    // the freeze report: the main thread was interrupted to write its own stack
    void StackHandler(int)
    {
        int saved = errno;
        int fd = g_stackFd.load();
        if (fd >= 0) {
            void* frames[64];
            int n = backtrace(frames, 64);
            backtrace_symbols_fd(frames, n, fd);
        }
        g_stackDone.store(1);
        errno = saved;
    }

    bool FindInPath(const char* exe, char* out, size_t outSize)
    {
        const char* path = std::getenv("PATH");
        if (!path) return false;
        std::string p(path);
        size_t start = 0;
        while (start <= p.size()) {
            size_t end = p.find(':', start);
            std::string dir = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
            // only absolute folders: "" or "." would mean the current folder (the project), where
            // anyone could leave a fake "gdb" to be run when the editor crashes
            if (!dir.empty() && dir[0] == '/') {
                std::string full = dir + "/" + exe;
                if (access(full.c_str(), X_OK) == 0 && full.size() < outSize) { memcpy(out, full.c_str(), full.size() + 1); return true; }
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
        return false;
    }
}

void InstallCrashHandler(const std::string& stem, const std::string& logPath, bool debugger)
{
    snprintf(g_txtPath, sizeof(g_txtPath), "%s_crash.txt", stem.c_str());
    snprintf(g_corePath, sizeof(g_corePath), "%s_crash.core", stem.c_str());
    snprintf(g_logPath, sizeof(g_logPath), "%s", logPath.c_str());
    snprintf(g_pidText, sizeof(g_pidText), "%d", (int)getpid());
    snprintf(g_coreCommand, sizeof(g_coreCommand), "generate-core-file %s", g_corePath);
    if (const char* home = std::getenv("HOME")) snprintf(g_homeEnv, sizeof(g_homeEnv), "HOME=%s", home);
    g_haveGdb = debugger && FindInPath("gdb", g_gdbPath, sizeof(g_gdbPath));
    g_debugger = debugger;
    {
        int i = 0;
        for (const char* a : { "gdb", "-nx", "-batch", "-iex", "set debuginfod enabled off", "-iex", "set auto-load off",
                               "-p", (const char*)g_pidText, "-ex", "thread apply all bt 30" }) g_btArgs[i++] = a;
        g_btArgs[i] = nullptr;
        i = 0;
        for (const char* a : { "gdb", "-nx", "-batch", "-iex", "set debuginfod enabled off", "-iex", "set auto-load off",
                               "-p", (const char*)g_pidText, "-ex", (const char*)g_coreCommand }) g_coreArgs[i++] = a;
        g_coreArgs[i] = nullptr;
    }

    // Allow our own gdb child to attach (Yama ptrace_scope=1 blocks it otherwise)
#if defined(PR_SET_PTRACER)
    prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY, 0, 0, 0);
#endif
    prctl(PR_SET_DUMPABLE, 1, 0, 0, 0);
    if (!g_haveGdb && debugger) {
        // No gdb: at least let the OS keep a core (see `coredumpctl list`)
        struct rlimit rl = { RLIM_INFINITY, RLIM_INFINITY };
        setrlimit(RLIMIT_CORE, &rl);
    }

    // Warm up backtrace() now (it loads libgcc lazily, which isn't safe in a handler)
    void* warm[2];
    backtrace(warm, 2);

    // Separate stack so even a stack overflow can be reported
    if (g_altStack.empty()) {
        g_altStack.resize(64 * 1024);
        stack_t ss {};
        ss.ss_sp = &g_altStack[0];
        ss.ss_size = g_altStack.size();
        sigaltstack(&ss, nullptr);
    }

    struct sigaction sa {};
    sa.sa_sigaction = Handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    for (int sig : { SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS })
        sigaction(sig, &sa, nullptr);

    // the freeze report's signal (this is the main thread: it opens the project / game)
    g_mainThread = pthread_self();
    g_haveMainThread = true;
    g_stackSignal = SIGRTMIN + 6;
    struct sigaction st {};
    st.sa_handler = StackHandler;
    st.sa_flags = SA_RESTART;
    sigemptyset(&st.sa_mask);
    sigaction(g_stackSignal, &st, nullptr);
}

bool WriteFreezeReport(const std::string& path, const std::string& header, bool everyThread)
{
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    Write(fd, header.c_str());
    bool closeIt = true;
    if (everyThread) {
        if (!g_debugger) { close(fd); unlink(path.c_str()); return false; }   // (games: the main thread's stack is it)
        if (g_haveGdb) { Write(fd, "\nEvery thread (gdb):\n"); RunGdb(g_btArgs, fd, 20); }
        else Write(fd, "\n(install gdb to get every thread's stack here)\n");
    } else if (g_haveMainThread && g_stackSignal) {
        Write(fd, "\nThe main thread's call stack (most recent call first):\n");
        g_stackDone.store(0);
        g_stackFd.store(fd);
        if (pthread_kill(g_mainThread, g_stackSignal) == 0)
            for (int i = 0; i < 40 && !g_stackDone.load(); ++i) usleep(50000);
        if (!g_stackDone.load()) {
            Write(fd, "  (it didn't answer within 2 s: it's waiting inside the system - a driver, the VR runtime, a lock)\n");
            closeIt = false;                               // (it may still write when it wakes: keep the file open)
        }
        g_stackFd.store(-1);
        Write(fd, g_debugger ? "\nTip: names like Plugins*.so / GameScripts*.so point at your project code. With gdb installed, the\n"
                               "watchdog writes every thread's stack (with function names) if it stays stuck 10 s longer.\n"
                             : "\nTip: _ZN2BE...E names are engine / plugin functions (c++filt makes them readable); /proc/self/fd/N\n"
                               "is the game's plugin library (your Plugins / GameScripts code).\n");
    }
    Write(fd, "\nLoaded libraries / memory map:\n");
    CopyFile(fd, "/proc/self/maps");
    if (closeIt) close(fd);
    return true;
}

} // namespace Platform
} // namespace BE
#endif
