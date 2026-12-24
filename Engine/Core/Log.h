// =============================================================================
//  Log.h  -  Engine logging (shows up in the editor Console window).
//
//  Usage (works from scripts too, like Unity's Debug.Log):
//      Log::Info("Player spawned at %f", x);
//      Log::Warn("Low health");
//      Log::Error("Missing shader: %s", path.c_str());
//
//  Every line is also written to the project's Log/ folder
//  (Log/Editor_<date>_<time>.log), flushed immediately, so the file is
//  complete even if the engine crashes.
// =============================================================================
#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <cstdio>

namespace BE {

enum class LogLevel { Info, Warning, Error };

struct LogEntry {
    LogLevel    level;
    std::string message;
    double      time;    // seconds since editor start
};

// The compiler checks Log::Info("%d", x) like printf: a wrong % type or a message used as the
// format (Log::Info(text) instead of Log::Info("%s", text)) is a warning, not a crash later.
#if defined(__MINGW32__)
#define BE_PRINTF_FORMAT(f, a) __attribute__((format(gnu_printf, f, a)))   // MinGW's C99 printf (%zu works)
#elif defined(__GNUC__) || defined(__clang__)
#define BE_PRINTF_FORMAT(f, a) __attribute__((format(printf, f, a)))
#else
#define BE_PRINTF_FORMAT(f, a)
#endif

class Log {
public:
    static void Info (const char* fmt, ...) BE_PRINTF_FORMAT(1, 2);
    static void Warn (const char* fmt, ...) BE_PRINTF_FORMAT(1, 2);
    static void Error(const char* fmt, ...) BE_PRINTF_FORMAT(1, 2);
    static void Write(LogLevel level, const std::string& message);
    // A line printed by a program we started (or captured from printf): a line that's already in
    // our own "[info] / [warn] / [ERROR] text" form keeps its level instead of getting a second tag.
    static void WriteCaptured(LogLevel level, const std::string& line);

    // Console access (thread-safe copy)
    static std::vector<LogEntry> GetEntries();
    static size_t Count();
    static void Clear();

    // Where log lines are echoed for a terminal. Output capture points these
    // at the real terminal so captured printf output doesn't loop back.
    static void SetEchoStreams(FILE* out, FILE* err);

    // Session log file (opened when a project is opened)
    static bool OpenFile(const std::string& path);
    static void CloseFile();
    static std::string FilePath();
};

} // namespace BE
