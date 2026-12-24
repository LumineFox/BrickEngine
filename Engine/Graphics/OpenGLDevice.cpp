#include "Graphics/OpenGLDevice.h"
#include "Graphics/GL.h"
#include "Graphics/GpuCaps.h"
#include "Project/ProjectSettings.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace BE {

static void QuietGlfwError(int, const char*) {}   // while trying OpenGL versions, failures are expected

GLFWwindow* OpenGLDevice::MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings)
{
    // Highest OpenGL first (Automatic), or start at the version picked in Project Settings and go down
    const auto& versions = ProjectSettings::OpenGLVersions();
    bool automatic = settings.graphicsApi == GraphicsAPI::Vulkan || settings.openglVersion <= 0;
    size_t first = automatic ? 0 : std::min((size_t)settings.openglVersion - 1, versions.size() - 1);

    GLFWerrorfun previous = glfwSetErrorCallback(QuietGlfwError);
    GLFWwindow* window = nullptr;
    for (size_t i = first; i < versions.size() && !window; ++i) {
        glfwDefaultWindowHints();
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, versions[i].first);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, versions[i].second);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, settings.gpuMessages ? GLFW_TRUE : GLFW_FALSE);
        glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
        Platform::ApplyWindowHints(settings);
        window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
        if (window && !automatic && i != first)
            Log::Warn("OpenGL %d.%d isn't available on this GPU - using %d.%d", versions[first].first, versions[first].second, versions[i].first, versions[i].second);
    }
    glfwSetErrorCallback(previous);
    if (!window) Log::Error("Could not create a window with OpenGL 3.3 or newer. Is your GPU driver installed?");
    return window;
}

// "4.6.0 NVIDIA 580.95.05" -> "NVIDIA 580.95.05",  "4.5 (Core Profile) Mesa 25.2.8" -> "Mesa 25.2.8"
static std::string DriverFromVersion(const std::string& vendor, const std::string& version)
{
    size_t i = 0;
    while (i < version.size() && (std::isdigit((unsigned char)version[i]) || version[i] == '.')) ++i;
    std::string rest = version.substr(i);
    const char* profile = "(Core Profile)";
    size_t p = rest.find(profile);
    if (p != std::string::npos) rest.erase(p, std::strlen(profile));
    size_t a = rest.find_first_not_of(' ');
    if (a == std::string::npos) return vendor;
    rest = rest.substr(a);
    while (!rest.empty() && rest.back() == ' ') rest.pop_back();
    return rest;
}

static void* GetGLProc(const char* name) { return (void*)glfwGetProcAddress(name); }

bool OpenGLDevice::Init(GLFWwindow* window, const ProjectSettings& settings)
{
    m_window = window;
    glfwMakeContextCurrent(window);
    if (!LoadOpenGL(&GetGLProc)) return false;
    GpuCaps::Detect();                                  // what this GPU can do -> the renderer uses the best path
    GpuCaps::Get().Limit(settings.useAnisotropic, settings.useShaderCache, settings.useTextureStorage);
    if (settings.gpuMessages) GpuCaps::EnableDebugMessages();
    SetVSync(settings.vsync);

    const GpuCaps& caps = GpuCaps::Get();
    m_info.backend    = GraphicsBackend::OpenGL;
    m_info.api        = caps.VersionString();
    m_info.deviceName = caps.renderer;
    m_info.deviceType = "";
    m_info.driver     = DriverFromVersion(caps.vendor, caps.version);
    return true;
}

void OpenGLDevice::EndFrame()          { glfwSwapBuffers(m_window); }
// OpenGL has no way to ask for triple buffering. On Wayland, not waiting (interval 0) is exactly that: the desktop
// shows the newest finished frame, whole. Elsewhere not waiting can tear, so On is VSync there.
void OpenGLDevice::SetVSync(bool on)
{
    const bool wayland = std::strcmp(Platform::WindowSystemName(), "Wayland") == 0;
    glfwSwapInterval(on && !wayland ? 1 : 0);
    const char* what = wayland ? "triple buffering" : on ? "VSync (OpenGL has no triple buffering here - Vulkan does)" : "off";
    if (std::strcmp(what, GraphicsDevice::SyncInUse()) != 0) Log::Info("Sync: %s", what);
    GraphicsDevice::SetSyncInUse(what);
}

} // namespace BE
