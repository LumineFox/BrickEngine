// =============================================================================
//  Timers.h (Brickgamelibs) - run code later, or again and again.
//
//      Timers::After(2.0f, [this] { Log::Info("2 seconds later"); }, GetBrick());
//      int id = Timers::Every(0.5f, [this] { Shoot(); }, GetBrick());
//      Timers::Cancel(id);
//
//  Pass the brick as the owner when the lambda uses `this`: if that brick is
//  destroyed, its timers are cancelled automatically (no dangling pointers).
//  All timers stop when Play mode stops.  Paused game = paused timers.
// =============================================================================
#pragma once
#include <functional>

namespace BE {

class Brick;

struct Timers {
    static int  After(float seconds, std::function<void()> fn, Brick* owner = nullptr);
    static int  Every(float seconds, std::function<void()> fn, Brick* owner = nullptr);
    static void Cancel(int timerId);
    static void CancelAll(Brick* owner);
    static int  Count();
};

} // namespace BE
