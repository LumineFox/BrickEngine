// =============================================================================
//  Watchdog.h  -  notices when the game (or the editor) stops answering.
//
//  The main loop beats once a frame (Beat). When no beat comes for a few seconds - the window would say "not
//  responding" - a thread writes what the main thread is doing to Log/<session>_freeze.txt: the last step it
//  started (Step) and its call stack, and says so in the log. Stuck for longer: every thread's stack too (Linux, when
//  gdb is installed: Log/<session>_freeze_threads.txt; Windows: Log/<session>_freeze.dmp has them all). It carries on
//  watching; when frames come again the log says how long it was stuck.
//
//  The crash handler writes the step as well, so a crash report says what was going on (e.g. "Update: Grabbable").
// =============================================================================
#pragma once
#include <cstddef>
#include <string>

namespace BE {
namespace Watchdog {

// Starts watching (again: a new report name / limit). `seconds` without a frame = a freeze.
void Start(const std::string& reportStem, double seconds);
void Stop();

// Once per frame, from the main loop
void Beat();

// What the main thread does now. Only strings that stay alive: literals, component type names.
void Step(const char* what, const char* who = nullptr);

// "what: who" into out (always ends with '\0'). Signal safe - no locks, no memory: the crash handler uses it.
size_t Describe(char* out, size_t size);

// A wait the user is part of (a file dialog, a message box): no freeze report while it lasts
struct Waiting {
    explicit Waiting(const char* why);
    ~Waiting();
    Waiting(const Waiting&) = delete;
    Waiting& operator=(const Waiting&) = delete;
};

} // namespace Watchdog
} // namespace BE
