#include "Graphics/VulkanGLDevice.h"
#include "Graphics/VulkanGL.h"
#include "Graphics/GL.h"
#include "Graphics/GpuCaps.h"
#include "Project/ProjectSettings.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace BE {

GLFWwindow* VulkanGLDevice::MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings)
{
    std::string err;
    if (!Vk::OpenLoader(err)) { Log::Error("Vulkan: %s", err.c_str()); return nullptr; }
    if (!glfwVulkanSupported()) { Log::Error("Vulkan: GLFW can't find a working Vulkan driver for windows"); return nullptr; }
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);          // Vulkan draws into this window, no OpenGL context
    glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
    Platform::ApplyWindowHints(settings);
    GLFWwindow* window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window) Log::Error("Vulkan: could not create a window");
    return window;
}

bool VulkanGLDevice::Init(GLFWwindow* window, const ProjectSettings& settings)
{
    if (!m_core.Init(window, settings, false)) return false;
    if (!VulkanGL::Init(m_core)) return false;
    m_rendererUp = true;
    if (!LoadOpenGL(&VulkanGL::GetProc)) return false;       // the engine's GL functions now run on Vulkan
    GpuCaps::Detect();
    GpuCaps::Get().Limit(settings.useAnisotropic, settings.useShaderCache, settings.useTextureStorage);
    return true;
}

void VulkanGLDevice::Shutdown()
{
    if (m_rendererUp) VulkanGL::Shutdown();
    m_rendererUp = false;
    m_core.Shutdown();
}

bool VulkanGLDevice::BeginFrame()      { return VulkanGL::BeginFrame(); }
void VulkanGLDevice::EndFrame()        { VulkanGL::SwapBuffers(); }
void VulkanGLDevice::SetVSync(bool on) { VulkanGL::SetVSync(on); }

} // namespace BE
