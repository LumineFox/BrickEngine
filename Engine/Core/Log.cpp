#include "Core/Log.h"
#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <chrono>
#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace BE {

namespace {
    std::mutex            g_mutex;
    std::vector<LogEntry> g_entries;
    const auto            g_start = std::chrono::steady_clock::now();
    const size_t          kMaxEntries = 5000;
    FILE*                 g_file = nullptr;
    FILE*                 g_echoOut = nullptr;   // null = stdout / stderr
    FILE*                 g_echoErr = nullptr;
    std::string           g_filePath;

    std::string Format(const char* fmt, va_list args)
    {
        va_list copy;
        va_copy(copy, args);
        int n = std::vsnprintf(nullptr, 0, fmt, copy);
        va_end(copy);
        if (n <= 0) return std::string();
        std::string out((size_t)n, '\0');
        std::vsnprintf(&out[0], (size_t)n + 1, fmt, args);
        return out;
    }
}

void Log::Write(LogLevel level, const std::string& message)
{
    double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    const char* tag = level == LogLevel::Info ? "info" : level == LogLevel::Warning ? "warn" : "ERROR";
    FILE* echo = level == LogLevel::Error ? (g_echoErr ? g_echoErr : stderr) : (g_echoOut ? g_echoOut : stdout);
    std::fprintf(echo, "[%s] %s\n", tag, message.c_str());
    std::fflush(echo);
#if defined(__ANDROID__)
    // Android: the log goes to logcat (adb logcat -s BrickEngine)
    __android_log_write(level == LogLevel::Error ? ANDROID_LOG_ERROR : level == LogLevel::Warning ? ANDROID_LOG_WARN : ANDROID_LOG_INFO,
                        "BrickEngine", message.c_str());
#endif

    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) {
        std::fprintf(g_file, "[%9.3f] [%s] %s\n", t, tag, message.c_str());
        std::fflush(g_file);   // keep the file complete if we crash right after
    }
    if (g_entries.size() >= kMaxEntries)
        g_entries.erase(g_entries.begin(), g_entries.begin() + kMaxEntries / 4);
    g_entries.push_back({ level, message, t });
}

#define BE_LOG_IMPL(level) \
    va_list args; va_start(args, fmt); std::string s = Format(fmt, args); va_end(args); Write(level, s);

void Log::Info (const char* fmt, ...) { BE_LOG_IMPL(LogLevel::Info) }
void Log::Warn (const char* fmt, ...) { BE_LOG_IMPL(LogLevel::Warning) }
void Log::Error(const char* fmt, ...) { BE_LOG_IMPL(LogLevel::Error) }

std::vector<LogEntry> Log::GetEntries()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_entries;
}

size_t Log::Count()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_entries.size();
}

void Log::Clear()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_entries.clear();
}

void Log::WriteCaptured(LogLevel level, const std::string& line)
{
    struct Tag { const char* text; LogLevel level; };
    static const Tag tags[] = { { "[info] ", LogLevel::Info }, { "[warn] ", LogLevel::Warning }, { "[ERROR] ", LogLevel::Error } };
    for (const Tag& t : tags) {
        size_t n = std::strlen(t.text);
        if (line.compare(0, n, t.text) == 0) { Write(t.level, line.substr(n)); return; }
    }
    Write(level, line);
}

void Log::SetEchoStreams(FILE* out, FILE* err) { g_echoOut = out; g_echoErr = err; }

bool Log::OpenFile(const std::string& path)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) std::fclose(g_file);
    g_file = std::fopen(path.c_str(), "w");
    g_filePath = g_file ? path : std::string();
    if (!g_file) return false;
    // Write what was logged before the file existed (startup messages)
    for (const LogEntry& e : g_entries) {
        const char* tag = e.level == LogLevel::Info ? "info" : e.level == LogLevel::Warning ? "warn" : "ERROR";
        std::fprintf(g_file, "[%9.3f] [%s] %s\n", e.time, tag, e.message.c_str());
    }
    std::fflush(g_file);
    return true;
}

void Log::CloseFile()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) std::fclose(g_file);
    g_file = nullptr;
}

std::string Log::FilePath()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_filePath;
}

} // namespace BE
