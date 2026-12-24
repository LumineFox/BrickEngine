#include "Core/Input.h"

namespace BE {

namespace {
    const int kKeys = (int)Key::Count;
    bool g_now[kKeys] = {}, g_prev[kKeys] = {};
    bool g_mouseNow[3] = {}, g_mousePrev[3] = {};
    vec2 g_mouse { 0.0f }, g_mousePrevPos { 0.0f };
}

bool Input::GetKey(Key k)     { return g_now[(int)k]; }
bool Input::GetKeyDown(Key k) { return g_now[(int)k] && !g_prev[(int)k]; }
bool Input::GetKeyUp(Key k)   { return !g_now[(int)k] && g_prev[(int)k]; }
bool Input::GetMouseButton(int b)     { return b >= 0 && b < 3 && g_mouseNow[b]; }
bool Input::GetMouseButtonDown(int b) { return b >= 0 && b < 3 && g_mouseNow[b] && !g_mousePrev[b]; }
vec2 Input::MousePosition() { return g_mouse; }
static vec2 g_viewSize(0.0f);
vec2 Input::ViewSize() { return g_viewSize; }
void Input::SetViewSize(const vec2& s) { g_viewSize = s; }
static bool g_lockWanted = false, g_locked = false;
static int  g_skipDelta = 0;                      // the frames after the cursor is locked / let go: its jump isn't a move
static bool g_swallowMouse = false;               // the click that took the cursor: the game doesn't see it (until let go)
vec2 Input::MouseDelta()    { return g_skipDelta > 0 ? vec2(0.0f) : g_mouse - g_mousePrevPos; }
void Input::LockCursor(bool lock)       { g_lockWanted = lock; }
bool Input::CursorLockWanted()          { return g_lockWanted; }
bool Input::CursorLocked()              { return g_locked; }
void Input::SetCursorLocked(bool locked)
{
    if (locked == g_locked) return;
    g_locked = locked;
    g_skipDelta = 2;
    if (locked) g_swallowMouse = true;            // (ends at once if no button is down)
}

float Input::Horizontal()
{
    float v = 0.0f;
    if (GetKey(Key::D) || GetKey(Key::Right)) v += 1.0f;
    if (GetKey(Key::A) || GetKey(Key::Left))  v -= 1.0f;
    return v;
}

float Input::Vertical()
{
    float v = 0.0f;
    if (GetKey(Key::W) || GetKey(Key::Up))   v += 1.0f;
    if (GetKey(Key::S) || GetKey(Key::Down)) v -= 1.0f;
    return v;
}

void Input::BeginFrame()
{
    for (int i = 0; i < kKeys; ++i) g_prev[i] = g_now[i];
    for (int i = 0; i < 3; ++i) g_mousePrev[i] = g_mouseNow[i];
    g_mousePrevPos = g_mouse;
    if (g_skipDelta > 0) --g_skipDelta;
}

void Input::SetKey(Key k, bool down)          { g_now[(int)k] = down; }
void Input::SetMouseButton(int b, bool down)
{
    if (b < 0 || b >= 3) return;
    static bool raw[3] = {};                       // what the mouse really does
    raw[b] = down;
    if (g_swallowMouse && !raw[0] && !raw[1] && !raw[2]) g_swallowMouse = false;
    g_mouseNow[b] = down && !g_swallowMouse;       // the taking click stays up for the game until it's let go
}
void Input::SetMousePosition(const vec2& p)   { g_mouse = p; }
void Input::ReleaseAll()
{
    for (int i = 0; i < kKeys; ++i) g_now[i] = false;
    for (int i = 0; i < 3; ++i) SetMouseButton(i, false);
}

} // namespace BE
