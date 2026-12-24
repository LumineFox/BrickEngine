// Watchdog.cpp - see Watchdog.h
#include "Core/Watchdog.h"
#include "Core/Log.h"
#include "Platform/Platform.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

namespace BE {
namespace Watchdog {

namespace {
    std::atomic<uint64_t>    g_beats { 0 };
    std::atomic<const char*> g_what { "starting" }, g_who { nullptr };
    std::atomic<int>         g_waiting { 0 };
    std::atomic<bool>        g_run { false };
    std::thread              g_thread;
    std::mutex               g_mutex;           // g_stem, g_limit, the thread's sleep
    std::condition_variable  g_wake;
    std::string              g_stem;
    double                   g_limit = 6.0;
    using Clock = std::chrono::steady_clock;

    // what the step usually means - the report is read by people who didn't write the engine
    const char* Hint(const char* what)
    {
        if (!what) return "";
        if (std::strstr(what, "present")) return "Waiting for the screen to take the picture: the graphics driver, VSync or the desktop's compositor is holding it up.";
        if (std::strstr(what, "xrWaitFrame") || std::strstr(what, "headset")) return "Waiting for the VR runtime (the headset software): it isn't giving the game its next frame.";
        if (std::strstr(what, "Update") || std::strstr(what, "Start") || std::strstr(what, "Awake")) return "Inside that component's code (or a Lua script it called).";
        return "";
    }

    void Report(int level, double stuck, const std::string& stem)
    {
        char step[256];
        Describe(step, sizeof(step));
        const char* what = g_what.load();
        std::string path = stem + (level == 1 ? "_freeze.txt" : "_freeze_threads.txt");
        char header[1024];
        std::snprintf(header, sizeof(header),
                      "==== Brick Engine freeze report ====\n"
                      "The main loop hasn't finished a frame for %.1f s (the window says \"not responding\").\n"
                      "Doing: %s\n%s%s",
                      stuck, step, Hint(what), *Hint(what) ? "\n" : "");
        bool ok = Platform::WriteFreezeReport(path, header, level == 2);
        if (level == 1) Log::Warn("Watchdog: no frame for %.0f s - stuck in: %s%s%s", stuck, step,
                                  ok ? ". Its call stack: " : "", ok ? path.c_str() : "");
        else if (ok) Log::Warn("Watchdog: still stuck after %.0f s - every thread's stack: %s", stuck, path.c_str());
    }

    void Loop()
    {
        uint64_t last = g_beats.load();
        Clock::time_point since = Clock::now();
        int reports = 0;                                   // for this freeze: 1 = main thread written, 2 = every thread
        std::unique_lock<std::mutex> lock(g_mutex);
        while (g_run) {
            g_wake.wait_for(lock, std::chrono::milliseconds(250));
            if (!g_run) break;
            uint64_t beats = g_beats.load(std::memory_order_relaxed);
            Clock::time_point now = Clock::now();
            double stuck = std::chrono::duration<double>(now - since).count();
            if (beats != last || g_waiting.load() > 0) {
                if (reports) Log::Info("Watchdog: frames again (it was stuck for %.1f s)", stuck);
                last = beats;
                since = now;
                reports = 0;
                continue;
            }
            int level = reports == 0 && stuck >= g_limit ? 1 : reports == 1 && stuck >= g_limit + 10.0 ? 2 : 0;
            if (level) {
                reports = level;
                std::string stem = g_stem;
                lock.unlock();                             // (writing it can take a while: Start / Stop aren't held up)
                Report(level, stuck, stem);
                lock.lock();
            }
        }
    }
}

void Start(const std::string& reportStem, double seconds)
{
#if defined(__ANDROID__)
    (void)reportStem; (void)seconds;                        // (Android has its own "isn't responding", and a game in the
    return;                                                 //  background really does stop: no false reports)
#endif
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_stem = reportStem;
        g_limit = seconds > 1.0 ? seconds : 1.0;
    }
    g_beats.fetch_add(1);                                   // (whatever came before doesn't count)
    if (g_run.exchange(true)) return;
    g_thread = std::thread(Loop);
    static bool once = false;
    if (!once) { once = true; std::atexit([] { Stop(); }); }   // (every way out joins the thread first)
}

void Stop()
{
    if (!g_run.exchange(false)) return;
    g_wake.notify_all();
    if (g_thread.joinable()) g_thread.join();
}

void Beat() { g_beats.fetch_add(1, std::memory_order_relaxed); }

void Step(const char* what, const char* who)
{
    g_what.store(what, std::memory_order_relaxed);
    g_who.store(who, std::memory_order_relaxed);
}

size_t Describe(char* out, size_t size)
{
    if (!out || size == 0) return 0;
    const char* what = g_what.load(std::memory_order_relaxed);
    const char* who = g_who.load(std::memory_order_relaxed);
    size_t n = 0;
    auto add = [&](const char* s) { while (s && *s && n + 1 < size) out[n++] = *s++; };
    add(what ? what : "?");
    if (who) { add(": "); add(who); }
    out[n] = '\0';
    return n;
}

Waiting::Waiting(const char*) { g_waiting.fetch_add(1); }
Waiting::~Waiting() { g_waiting.fetch_sub(1); Beat(); }

} // namespace Watchdog
} // namespace BE
