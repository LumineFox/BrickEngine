// =============================================================================
//  AndroidGlfw.cpp  -  a small stand-in for GLFW on Android (GLFW itself has no Android support).
//
//  The engine and the editor's ImGui backend talk to GLFW for the window, input, time and the Vulkan
//  surface. On Android those functions are implemented here on top of native_app_glue: the app's
//  window (ANativeWindow), touch and key events, and vkCreateAndroidSurfaceKHR. Only what the engine
//  uses is real; the rest (monitors, cursors, clipboard, window position ...) answers sensibly and does
//  nothing.  Touch: the first finger is the mouse (left button + position), so buttons and UI work.
//  The Back button is Escape.
// =============================================================================
#if defined(__ANDROID__)
#include "Platform/Android/AndroidApp.h"
#include "vulkan/vulkan_core.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <android_native_app_glue.h>
#include <android/native_window.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/configuration.h>
#include <android/log.h>
#include <android/window.h>
#include <dlfcn.h>
#include <time.h>
#include <cstring>
#include <string>

struct GLFWwindow {
    ANativeWindow* native = nullptr;
    bool shouldClose = false, focused = true;
    void* user = nullptr;
    int width = 0, height = 0;
    double cursorX = 0, cursorY = 0;
    unsigned char keys[GLFW_KEY_LAST + 1] = {};
    unsigned char buttons[GLFW_MOUSE_BUTTON_LAST + 1] = {};
    int inputModeCursor = GLFW_CURSOR_NORMAL;
    GLFWkeyfun key = nullptr; GLFWcharfun chr = nullptr; GLFWmousebuttonfun button = nullptr;
    GLFWcursorposfun cursorPos = nullptr; GLFWcursorenterfun cursorEnter = nullptr; GLFWscrollfun scroll = nullptr;
    GLFWwindowfocusfun focus = nullptr; GLFWwindowsizefun size = nullptr; GLFWframebuffersizefun fbSize = nullptr;
    GLFWwindowposfun pos = nullptr; GLFWwindowclosefun close = nullptr; GLFWwindowcontentscalefun scale = nullptr;
    GLFWdropfun drop = nullptr;
};
struct GLFWmonitor { int dummy; };
struct GLFWcursor { int dummy; };

namespace {
    android_app* g_app = nullptr;
    GLFWwindow*  g_window = nullptr;          // the one window (Android apps have one)
    GLFWmonitor  g_monitor {};
    GLFWcursor   g_cursor {};
    GLFWerrorfun g_error = nullptr;
    double       g_start = 0.0;

    double Now()
    {
        timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
    }

    float Density()
    {
        int dpi = g_app && g_app->config ? AConfiguration_getDensity(g_app->config) : 160;
        if (dpi <= 0 || dpi == ACONFIGURATION_DENSITY_ANY || dpi == ACONFIGURATION_DENSITY_NONE) dpi = 160;
        return (float)dpi / 160.0f;
    }

    // The window's size can change any time (rotation, split screen): checked after every batch of events
    void CheckSize()
    {
        if (!g_window) return;
        ANativeWindow* nw = g_app ? g_app->window : nullptr;
        int w = nw ? ANativeWindow_getWidth(nw) : 0, h = nw ? ANativeWindow_getHeight(nw) : 0;
        g_window->native = nw;
        if (w <= 0 || h <= 0 || (w == g_window->width && h == g_window->height)) return;
        g_window->width = w;
        g_window->height = h;
        if (g_window->size) g_window->size(g_window, w, h);
        if (g_window->fbSize) g_window->fbSize(g_window, w, h);
    }

    int KeyFromAndroid(int32_t code)
    {
        if (code >= AKEYCODE_A && code <= AKEYCODE_Z) return GLFW_KEY_A + (code - AKEYCODE_A);
        if (code >= AKEYCODE_0 && code <= AKEYCODE_9) return GLFW_KEY_0 + (code - AKEYCODE_0);
        switch (code) {
        case AKEYCODE_BACK: case AKEYCODE_ESCAPE: return GLFW_KEY_ESCAPE;
        case AKEYCODE_SPACE: return GLFW_KEY_SPACE;
        case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER: return GLFW_KEY_ENTER;
        case AKEYCODE_DEL: return GLFW_KEY_BACKSPACE;
        case AKEYCODE_FORWARD_DEL: return GLFW_KEY_DELETE;
        case AKEYCODE_TAB: return GLFW_KEY_TAB;
        case AKEYCODE_DPAD_UP: return GLFW_KEY_UP;
        case AKEYCODE_DPAD_DOWN: return GLFW_KEY_DOWN;
        case AKEYCODE_DPAD_LEFT: return GLFW_KEY_LEFT;
        case AKEYCODE_DPAD_RIGHT: return GLFW_KEY_RIGHT;
        case AKEYCODE_SHIFT_LEFT: return GLFW_KEY_LEFT_SHIFT;
        case AKEYCODE_SHIFT_RIGHT: return GLFW_KEY_RIGHT_SHIFT;
        case AKEYCODE_CTRL_LEFT: return GLFW_KEY_LEFT_CONTROL;
        case AKEYCODE_CTRL_RIGHT: return GLFW_KEY_RIGHT_CONTROL;
        case AKEYCODE_ALT_LEFT: return GLFW_KEY_LEFT_ALT;
        case AKEYCODE_ALT_RIGHT: return GLFW_KEY_RIGHT_ALT;
        case AKEYCODE_F1: return GLFW_KEY_F1; case AKEYCODE_F2: return GLFW_KEY_F2; case AKEYCODE_F3: return GLFW_KEY_F3;
        default: return GLFW_KEY_UNKNOWN;
        }
    }

    int32_t OnInput(android_app*, AInputEvent* event)
    {
        GLFWwindow* w = g_window;
        if (!w) return 0;
        if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
            int32_t action = AMotionEvent_getAction(event), kind = action & AMOTION_EVENT_ACTION_MASK;
            size_t index = (size_t)((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
            // the first finger is the mouse
            if ((kind == AMOTION_EVENT_ACTION_POINTER_DOWN || kind == AMOTION_EVENT_ACTION_POINTER_UP) && index != 0) return 1;
            w->cursorX = AMotionEvent_getX(event, 0);
            w->cursorY = AMotionEvent_getY(event, 0);
            if (w->cursorPos) w->cursorPos(w, w->cursorX, w->cursorY);
            if (kind == AMOTION_EVENT_ACTION_DOWN) {
                if (w->cursorEnter) w->cursorEnter(w, GLFW_TRUE);
                w->buttons[GLFW_MOUSE_BUTTON_LEFT] = GLFW_PRESS;
                if (w->button) w->button(w, GLFW_MOUSE_BUTTON_LEFT, GLFW_PRESS, 0);
            } else if (kind == AMOTION_EVENT_ACTION_UP || kind == AMOTION_EVENT_ACTION_CANCEL) {
                w->buttons[GLFW_MOUSE_BUTTON_LEFT] = GLFW_RELEASE;
                if (w->button) w->button(w, GLFW_MOUSE_BUTTON_LEFT, GLFW_RELEASE, 0);
            } else if (kind == AMOTION_EVENT_ACTION_SCROLL) {
                float v = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0), h = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
                if (w->scroll) w->scroll(w, h, v);
            }
            return 1;
        }
        if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
            int32_t code = AKeyEvent_getKeyCode(event), action = AKeyEvent_getAction(event);
            if (code == AKEYCODE_VOLUME_UP || code == AKEYCODE_VOLUME_DOWN || code == AKEYCODE_VOLUME_MUTE) return 0;   // the system's
            int key = KeyFromAndroid(code);
            if (key == GLFW_KEY_UNKNOWN) return 0;
            int state = action == AKEY_EVENT_ACTION_UP ? GLFW_RELEASE : (AKeyEvent_getRepeatCount(event) > 0 ? GLFW_REPEAT : GLFW_PRESS);
            w->keys[key] = state == GLFW_RELEASE ? GLFW_RELEASE : GLFW_PRESS;
            if (w->key) w->key(w, key, code, state, 0);
            if (state != GLFW_RELEASE && w->chr) {                  // plain characters for text fields
                if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) w->chr(w, (unsigned)('a' + key - GLFW_KEY_A));
                else if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) w->chr(w, (unsigned)('0' + key - GLFW_KEY_0));
                else if (key == GLFW_KEY_SPACE) w->chr(w, ' ');
            }
            return 1;                                                 // Back is ours (Escape), not "leave the app"
        }
        return 0;
    }

    void OnCommand(android_app* app, int32_t cmd)
    {
        switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
            CheckSize();
            break;
        case APP_CMD_TERM_WINDOW:
            // The game left the screen (home button, another app). For now the game ends here and starts
            // again from its start scene next time (keeping the Vulkan surface across this comes later).
            if (g_window) { g_window->shouldClose = true; g_window->native = nullptr; if (g_window->close) g_window->close(g_window); }
            break;
        case APP_CMD_GAINED_FOCUS: if (g_window) { g_window->focused = true;  if (g_window->focus) g_window->focus(g_window, GLFW_TRUE); }  break;
        case APP_CMD_LOST_FOCUS:   if (g_window) { g_window->focused = false; if (g_window->focus) g_window->focus(g_window, GLFW_FALSE); } break;
        case APP_CMD_WINDOW_RESIZED: case APP_CMD_CONFIG_CHANGED: case APP_CMD_CONTENT_RECT_CHANGED: CheckSize(); break;
        case APP_CMD_DESTROY: if (g_window) g_window->shouldClose = true; break;
        default: break;
        }
    }
}

namespace BE {
namespace AndroidApp {
    android_app*   App()    { return g_app; }
    AAssetManager* Assets() { return g_app && g_app->activity ? g_app->activity->assetManager : nullptr; }
    std::string    InternalDataPath() { return g_app && g_app->activity && g_app->activity->internalDataPath ? g_app->activity->internalDataPath : "."; }
    void Attach(android_app* app)
    {
        g_app = app;
        app->onAppCmd = OnCommand;
        app->onInputEvent = OnInput;
        g_start = Now();
    }
    void ProcessEvents(int timeoutMs)
    {
        if (!g_app) return;
        for (;;) {
            int events = 0;
            android_poll_source* source = nullptr;
            int id = ALooper_pollOnce(timeoutMs, nullptr, &events, (void**)&source);
            if (id == ALOOPER_POLL_TIMEOUT || id == ALOOPER_POLL_ERROR) break;
            if (source) source->process(g_app, source);
            if (g_app->destroyRequested) { if (g_window) g_window->shouldClose = true; break; }
            timeoutMs = 0;                                            // the rest that's already waiting
        }
        CheckSize();
    }
}
}

using namespace BE;

extern "C" {

// ---- init, errors, time ----
int glfwInit(void) { return g_app ? GLFW_TRUE : GLFW_FALSE; }
void glfwTerminate(void) {}
void glfwInitHint(int, int) {}
GLFWerrorfun glfwSetErrorCallback(GLFWerrorfun cb) { GLFWerrorfun old = g_error; g_error = cb; return old; }
int glfwGetError(const char** description) { if (description) *description = nullptr; return GLFW_NO_ERROR; }
double glfwGetTime(void) { return Now() - g_start; }
const char* glfwGetVersionString(void) { return "3.4 Android (Brick Engine)"; }
int glfwGetPlatform(void) { return GLFW_PLATFORM_NULL; }
int glfwPlatformSupported(int platform) { return platform == GLFW_PLATFORM_NULL ? GLFW_TRUE : GLFW_FALSE; }

// ---- window ----
void glfwDefaultWindowHints(void) {}
void glfwWindowHint(int, int) {}
void glfwWindowHintString(int, const char*) {}

GLFWwindow* glfwCreateWindow(int, int, const char*, GLFWmonitor*, GLFWwindow*)
{
    if (!g_app) return nullptr;
    while (!g_app->window && !g_app->destroyRequested) AndroidApp::ProcessEvents(-1);   // wait until Android gives us the screen
    if (!g_app->window) return nullptr;
    if (!g_window) g_window = new GLFWwindow();
    g_window->native = g_app->window;
    g_window->width = ANativeWindow_getWidth(g_app->window);
    g_window->height = ANativeWindow_getHeight(g_app->window);
    g_window->shouldClose = false;
    return g_window;
}
void glfwDestroyWindow(GLFWwindow* w) { if (w == g_window) { delete g_window; g_window = nullptr; } }
int  glfwWindowShouldClose(GLFWwindow* w) { return w && w->shouldClose ? GLFW_TRUE : GLFW_FALSE; }
void glfwSetWindowShouldClose(GLFWwindow* w, int value) { if (w) w->shouldClose = value != 0; }
void glfwSetWindowTitle(GLFWwindow*, const char*) {}
void glfwSetWindowIcon(GLFWwindow*, int, const GLFWimage*) {}
void glfwSetWindowOpacity(GLFWwindow*, float) {}
void glfwShowWindow(GLFWwindow*) {}
void glfwFocusWindow(GLFWwindow*) {}
void glfwIconifyWindow(GLFWwindow*) {}
void glfwMaximizeWindow(GLFWwindow*) {}
void glfwRestoreWindow(GLFWwindow*) {}
void glfwSetWindowSize(GLFWwindow*, int, int) {}
void glfwSetWindowPos(GLFWwindow*, int, int) {}
void glfwGetWindowPos(GLFWwindow*, int* x, int* y) { if (x) *x = 0; if (y) *y = 0; }
void glfwGetWindowSize(GLFWwindow* w, int* width, int* height) { if (width) *width = w ? w->width : 0; if (height) *height = w ? w->height : 0; }
void glfwGetFramebufferSize(GLFWwindow* w, int* width, int* height)
{
    ANativeWindow* nw = w && g_app ? g_app->window : nullptr;          // live: Vulkan asks while (re)making its images
    if (width) *width = nw ? ANativeWindow_getWidth(nw) : 0;
    if (height) *height = nw ? ANativeWindow_getHeight(nw) : 0;
}
void glfwGetWindowContentScale(GLFWwindow*, float* x, float* y) { float d = Density(); if (x) *x = d; if (y) *y = d; }
int  glfwGetWindowAttrib(GLFWwindow* w, int attrib)
{
    switch (attrib) {
    case GLFW_FOCUSED: return w && w->focused ? GLFW_TRUE : GLFW_FALSE;
    case GLFW_VISIBLE: case GLFW_HOVERED: return GLFW_TRUE;
    case GLFW_ICONIFIED: return w && w->native ? GLFW_FALSE : GLFW_TRUE;
    default: return GLFW_FALSE;
    }
}
void glfwSetWindowAttrib(GLFWwindow*, int, int) {}
void glfwSetWindowUserPointer(GLFWwindow* w, void* p) { if (w) w->user = p; }
void* glfwGetWindowUserPointer(GLFWwindow* w) { return w ? w->user : nullptr; }
GLFWmonitor* glfwGetWindowMonitor(GLFWwindow*) { return &g_monitor; }
void glfwSetWindowMonitor(GLFWwindow*, GLFWmonitor*, int, int, int, int, int) {}

// ---- events ----
void glfwPollEvents(void) { AndroidApp::ProcessEvents(0); }
void glfwWaitEventsTimeout(double timeout) { AndroidApp::ProcessEvents((int)(timeout * 1000.0)); }

// ---- OpenGL (not used on Android: the engine draws with Vulkan there) ----
void glfwMakeContextCurrent(GLFWwindow*) {}
GLFWwindow* glfwGetCurrentContext(void) { return g_window; }
void glfwSwapInterval(int) {}
void glfwSwapBuffers(GLFWwindow*) {}
GLFWglproc glfwGetProcAddress(const char*) { return nullptr; }

// ---- input ----
int  glfwGetKey(GLFWwindow* w, int key) { return w && key >= 0 && key <= GLFW_KEY_LAST ? w->keys[key] : GLFW_RELEASE; }
const char* glfwGetKeyName(int, int) { return nullptr; }
int  glfwGetMouseButton(GLFWwindow* w, int b) { return w && b >= 0 && b <= GLFW_MOUSE_BUTTON_LAST ? w->buttons[b] : GLFW_RELEASE; }
void glfwGetCursorPos(GLFWwindow* w, double* x, double* y) { if (x) *x = w ? w->cursorX : 0; if (y) *y = w ? w->cursorY : 0; }
void glfwSetCursorPos(GLFWwindow* w, double x, double y) { if (w) { w->cursorX = x; w->cursorY = y; } }
void glfwSetInputMode(GLFWwindow* w, int mode, int value) { if (w && mode == GLFW_CURSOR) w->inputModeCursor = value; }
int  glfwGetInputMode(GLFWwindow* w, int mode) { return w && mode == GLFW_CURSOR ? w->inputModeCursor : 0; }
GLFWcursor* glfwCreateStandardCursor(int) { return &g_cursor; }
GLFWcursor* glfwCreateCursor(const GLFWimage*, int, int) { return &g_cursor; }
void glfwDestroyCursor(GLFWcursor*) {}
void glfwSetCursor(GLFWwindow*, GLFWcursor*) {}
static std::string g_clipboard;
void glfwSetClipboardString(GLFWwindow*, const char* s) { g_clipboard = s ? s : ""; }
const char* glfwGetClipboardString(GLFWwindow*) { return g_clipboard.c_str(); }
int glfwJoystickPresent(int) { return GLFW_FALSE; }
int glfwJoystickIsGamepad(int) { return GLFW_FALSE; }
int glfwGetGamepadState(int, GLFWgamepadstate*) { return GLFW_FALSE; }
const float* glfwGetJoystickAxes(int, int* count) { if (count) *count = 0; return nullptr; }
const unsigned char* glfwGetJoystickButtons(int, int* count) { if (count) *count = 0; return nullptr; }
const unsigned char* glfwGetJoystickHats(int, int* count) { if (count) *count = 0; return nullptr; }

// ---- callbacks ----
#define BE_SET_CB(Name, Type, field) Type Name(GLFWwindow* w, Type cb) { if (!w) return nullptr; Type old = w->field; w->field = cb; return old; }
BE_SET_CB(glfwSetKeyCallback, GLFWkeyfun, key)
BE_SET_CB(glfwSetCharCallback, GLFWcharfun, chr)
BE_SET_CB(glfwSetMouseButtonCallback, GLFWmousebuttonfun, button)
BE_SET_CB(glfwSetCursorPosCallback, GLFWcursorposfun, cursorPos)
BE_SET_CB(glfwSetCursorEnterCallback, GLFWcursorenterfun, cursorEnter)
BE_SET_CB(glfwSetScrollCallback, GLFWscrollfun, scroll)
BE_SET_CB(glfwSetWindowFocusCallback, GLFWwindowfocusfun, focus)
BE_SET_CB(glfwSetWindowSizeCallback, GLFWwindowsizefun, size)
BE_SET_CB(glfwSetFramebufferSizeCallback, GLFWframebuffersizefun, fbSize)
BE_SET_CB(glfwSetWindowPosCallback, GLFWwindowposfun, pos)
BE_SET_CB(glfwSetWindowCloseCallback, GLFWwindowclosefun, close)
BE_SET_CB(glfwSetWindowContentScaleCallback, GLFWwindowcontentscalefun, scale)
BE_SET_CB(glfwSetDropCallback, GLFWdropfun, drop)
#undef BE_SET_CB
GLFWmonitorfun glfwSetMonitorCallback(GLFWmonitorfun) { return nullptr; }

// ---- monitor: the phone's screen ----
GLFWmonitor* glfwGetPrimaryMonitor(void) { return &g_monitor; }
GLFWmonitor** glfwGetMonitors(int* count) { static GLFWmonitor* list[1] = { &g_monitor }; if (count) *count = 1; return list; }
void glfwGetMonitorPos(GLFWmonitor*, int* x, int* y) { if (x) *x = 0; if (y) *y = 0; }
void glfwGetMonitorWorkarea(GLFWmonitor*, int* x, int* y, int* w, int* h)
{
    if (x) *x = 0;
    if (y) *y = 0;
    if (w) *w = g_window ? g_window->width : 0;
    if (h) *h = g_window ? g_window->height : 0;
}
void glfwGetMonitorContentScale(GLFWmonitor*, float* x, float* y) { float d = Density(); if (x) *x = d; if (y) *y = d; }
const GLFWvidmode* glfwGetVideoMode(GLFWmonitor*)
{
    static GLFWvidmode mode;
    mode.width = g_window ? g_window->width : 0; mode.height = g_window ? g_window->height : 0;
    mode.redBits = mode.greenBits = mode.blueBits = 8; mode.refreshRate = 60;
    return &mode;
}

// ---- Vulkan ----
static void* VulkanLib() { static void* lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL); return lib; }
int glfwVulkanSupported(void) { return VulkanLib() ? GLFW_TRUE : GLFW_FALSE; }
const char** glfwGetRequiredInstanceExtensions(uint32_t* count)
{
    static const char* exts[2] = { "VK_KHR_surface", "VK_KHR_android_surface" };
    if (count) *count = 2;
    return exts;
}

struct BeAndroidSurfaceCreateInfo { VkStructureType sType; const void* pNext; VkFlags flags; ANativeWindow* window; };
typedef VkResult (VKAPI_PTR* PFN_beCreateAndroidSurface)(VkInstance, const BeAndroidSurfaceCreateInfo*, const VkAllocationCallbacks*, VkSurfaceKHR*);

VkResult glfwCreateWindowSurface(VkInstance instance, GLFWwindow* window, const VkAllocationCallbacks* allocator, VkSurfaceKHR* surface)
{
    if (!window || !g_app || !g_app->window || !VulkanLib()) return VK_ERROR_INITIALIZATION_FAILED;
    auto getProc = (PFN_vkGetInstanceProcAddr)dlsym(VulkanLib(), "vkGetInstanceProcAddr");
    auto create = getProc ? (PFN_beCreateAndroidSurface)getProc(instance, "vkCreateAndroidSurfaceKHR") : nullptr;
    if (!create) return VK_ERROR_EXTENSION_NOT_PRESENT;
    BeAndroidSurfaceCreateInfo ci {};
    ci.sType = (VkStructureType)1000008000;                 // VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR
    ci.window = g_app->window;
    return create(instance, &ci, allocator, surface);
}

} // extern "C"
#endif
