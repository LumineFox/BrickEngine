#include "Graphics/GraphicsDevice.h"
#include "Graphics/OpenGLDevice.h"
#include "Graphics/VulkanGLDevice.h"
#include "Platform/Platform.h"
#define GLFW_INCLUDE_NONE   // no <GL/gl.h>: the engine has its own OpenGL declarations (GL.h)
#include <GLFW/glfw3.h>
#include <chrono>

namespace BE {

const char* BackendName(GraphicsBackend backend)
{
    return backend == GraphicsBackend::Vulkan ? "Vulkan" : "OpenGL";
}

static GraphicsDevice* g_active = nullptr;
GraphicsDevice* GraphicsDevice::Active()               { return g_active; }
void GraphicsDevice::SetActive(GraphicsDevice* device) { g_active = device; }

static bool g_vsync = true;
static int  g_frameLimit = 0;
static const char* g_syncInUse = "";

void GraphicsDevice::ApplyVSync(bool on)
{
    g_vsync = on;
    if (g_active) g_active->SetVSync(on);
}
bool GraphicsDevice::VSyncOn()                  { return g_vsync; }
const char* GraphicsDevice::SyncInUse()         { return g_syncInUse; }
void GraphicsDevice::SetSyncInUse(const char* what) { g_syncInUse = what ? what : ""; }
void GraphicsDevice::SetFrameRateLimit(int fps) { g_frameLimit = fps <= 0 ? 0 : (fps < kMinFrameRateLimit ? kMinFrameRateLimit : (fps > 1000 ? 1000 : fps)); }
int  GraphicsDevice::FrameRateLimit()           { return g_frameLimit; }

// The fastest monitor's refresh rate. (Which one the window is on isn't known on Wayland. Asked again every 10 s, not
// every frame: it's a round trip to the X server.)
static int MonitorRefresh(std::chrono::steady_clock::time_point now)
{
    static int rate = 0;
    static std::chrono::steady_clock::time_point asked;
    if (rate > 0 && now - asked < std::chrono::seconds(10)) return rate;
    asked = now;
    int count = 0, best = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int i = 0; i < count; ++i)
        if (const GLFWvidmode* m = glfwGetVideoMode(monitors[i])) if (m->refreshRate > best) best = m->refreshRate;
    rate = best >= 30 ? best : 60;
    return rate;
}

void GraphicsDevice::WaitForNextFrame(bool limitNow)
{
    using Clock = std::chrono::steady_clock;
    static Clock::time_point next = Clock::now();
    const Clock::time_point now = Clock::now();
    const int fps = limitNow ? g_frameLimit : (g_vsync ? MonitorRefresh(now) : 0);
    if (fps <= 0) { next = now; return; }
    const Clock::duration frame = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fps));
    next += frame;
    if (next < now - frame) next = now;        // a slow frame: carry on from now instead of rushing to catch up
    const double wait = std::chrono::duration<double>(next - now).count();
    if (!limitNow) { if (wait > 0.0) Platform::SleepSeconds(wait); return; }   // (editing: no need for the exact moment)
    if (wait > 0.002) Platform::SleepSeconds(wait - 0.0015);
    while (Clock::now() < next) {}             // the last moment: wait exactly
}

std::unique_ptr<GraphicsDevice> GraphicsDevice::Create(GraphicsBackend backend)
{
    if (backend == GraphicsBackend::Vulkan) return std::make_unique<VulkanGLDevice>();   // the engine renderer on Vulkan
    return std::make_unique<OpenGLDevice>();
}

} // namespace BE
