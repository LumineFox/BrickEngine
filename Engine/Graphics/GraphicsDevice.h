// =============================================================================
//  GraphicsDevice.h  -  the one place the engine meets a graphics API.
//
//  The window, frame start/end, vsync and "which GPU am I on" all go through a
//  GraphicsDevice, so the rest of the engine doesn't care whether it's running
//  on OpenGL or Vulkan:
//
//      auto device = GraphicsDevice::Create(GraphicsBackend::Vulkan);
//      window.Create("My Game", 1280, 720, settings, *device);   // device picks the window flags
//      device->Init(window.Handle(), settings);
//      while (running) {
//          if (device->BeginFrame()) { ...draw... device->EndFrame(); }
//      }
//      device->Shutdown();
//
//  Backends:
//    OpenGL  OpenGLDevice.cpp
//    Vulkan  VulkanGLDevice.cpp (VulkanDevice.cpp for the GPU + VulkanGL.cpp, which
//                                runs the engine's renderer on Vulkan)
// =============================================================================
#pragma once
#include <memory>
#include <string>

struct GLFWwindow;

namespace BE {
struct ProjectSettings;

enum class GraphicsBackend { OpenGL, Vulkan };
const char* BackendName(GraphicsBackend backend);   // "OpenGL" / "Vulkan"

struct GraphicsDeviceInfo {
    GraphicsBackend backend = GraphicsBackend::OpenGL;
    std::string api;          // "OpenGL 4.6", "Vulkan 1.3"
    std::string deviceName;   // "NVIDIA GeForce RTX 3060"
    std::string deviceType;   // "discrete GPU", "integrated GPU", ...
    std::string driver;       // driver name / version
};

class GraphicsDevice {
public:
    virtual ~GraphicsDevice();   // defined in the engine: one type info for engine and game code (Android)

    virtual GraphicsBackend Backend() const = 0;

    // Makes the OS window this device draws into. OpenGL needs a context made with the
    // window, Vulkan needs a window without one - so the device decides. GLFW is already
    // initialised when this runs. Returns nullptr on failure (the reason is in the Logs).
    virtual GLFWwindow* MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings) = 0;

    virtual bool Init(GLFWwindow* window, const ProjectSettings& settings) = 0;   // after MakeWindow
    virtual void Shutdown() = 0;

    virtual bool BeginFrame() = 0;   // false = skip drawing this frame (minimized, or the screen images are being rebuilt)
    virtual void EndFrame() = 0;     // shows the finished frame on screen
    virtual void SetVSync(bool on) = 0;

    virtual const GraphicsDeviceInfo& Info() const = 0;

    static std::unique_ptr<GraphicsDevice> Create(GraphicsBackend backend);

    // The device the editor / game is drawing with right now (nullptr before startup). Scripts read it
    // through Brickgamelibs:  GPU::API(), GPU::Summary() ...  /  Lua: GPU.API(), GPU.Summary() ...
    static GraphicsDevice* Active();
    static void SetActive(GraphicsDevice* device);

    // ---- Frame pacing: Project Settings > Graphics (Triple Buffering, FPS Limit), scripts (GPU::SetTripleBuffering /
    // SetFrameRateLimit) ----
    // On: triple buffering - the game draws as fast as it can and the screen shows the newest finished frame, whole (no
    // tearing, no waiting: Vulkan's MAILBOX, what NVIDIA Fast Sync / AMD Enhanced Sync do). Where there's no such thing
    // (OpenGL outside Wayland, phones, some GPUs): VSync. Off: every frame at once, it may tear.
    // (named VSync since before: plugins of existing projects call it)
    static void ApplyVSync(bool on);           // remembers it and tells the active device
    static bool VSyncOn();
    static const char* SyncInUse();            // what the main window really got, e.g. "triple buffering"
    static void SetSyncInUse(const char* what);   // (the devices; a literal)
    static constexpr int kMinFrameRateLimit = 20;
    static void SetFrameRateLimit(int fps);    // frames per second (at least 20), 0 = no limit
    static int  FrameRateLimit();
    // The main loop calls this once per frame, after showing it: waits so frames come at most FrameRateLimit()
    // times a second. limitNow = false (the editor while not playing): the limit isn't used, but with triple buffering
    // nothing else slows the editor down, so it stays at the monitor's refresh rate instead of using the whole GPU.
    static void WaitForNextFrame(bool limitNow);
};

} // namespace BE
