#include "Platform/Window.h"
#include "Platform/Platform.h"
#include "Project/ProjectSettings.h"
#include "Core/Log.h"
#include "Graphics/GpuCaps.h"
#include "Graphics/GraphicsDevice.h"
#include "Platform/WindowIcon.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

namespace BE {

static bool g_quietGlfw = false;      // set while doing things GLFW may report as "not supported" (harmless)
static void GlfwErrorCallback(int code, const char* description)
{
    if (!g_quietGlfw) Log::Error("GLFW error %d: %s", code, description);
}

// The brick icon in the title bar and taskbar (X11 and Windows). Wayland has no way for a program to
// set its own icon: there it comes from the brick-editor.desktop entry (see LinuxWindowing.cpp).
static void ApplyWindowIcon(GLFWwindow* window)
{
#if (GLFW_VERSION_MAJOR > 3) || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) return;
#endif
    GLFWimage images[WindowIcon::kCount];
    for (int i = 0; i < WindowIcon::kCount; ++i) {
        images[i].width = images[i].height = WindowIcon::kImages[i].size;
        images[i].pixels = const_cast<unsigned char*>(WindowIcon::kImages[i].rgba);
    }
    g_quietGlfw = true;               // older GLFW on Wayland reports "not supported" - not an error for us
    glfwSetWindowIcon(window, WindowIcon::kCount, images);
    g_quietGlfw = false;
}

bool Window::Create(const std::string& title, int width, int height, const ProjectSettings& settings, GraphicsDevice& device)
{
    glfwSetErrorCallback(GlfwErrorCallback);
    Platform::ConfigureWindowSystem(settings);      // Linux: Wayland first
    GraphicsCardChoice::Apply(settings.graphicsCard);  // which graphics card to run on
    if (!glfwInit()) { Log::Error("glfwInit failed"); return false; }

    m_window = device.MakeWindow(title, width, height, settings);   // OpenGL context / plain window for Vulkan
    if (!m_window) {
        glfwTerminate();
        return false;
    }
    ApplyWindowIcon(m_window);
    Platform::OnWindowCreated(m_window, settings);
    return true;
}

void Window::Destroy()
{
    if (m_window) glfwDestroyWindow(m_window);
    m_window = nullptr;
    glfwTerminate();
}

bool  Window::ShouldClose() const          { return glfwWindowShouldClose(m_window); }
void  Window::SetShouldClose(bool close)   { glfwSetWindowShouldClose(m_window, close ? GLFW_TRUE : GLFW_FALSE); }
void  Window::PollEvents()                 { glfwPollEvents(); }
void  Window::SetTitle(const std::string& t) { glfwSetWindowTitle(m_window, t.c_str()); }
void  Window::GetFramebufferSize(int& w, int& h) const { glfwGetFramebufferSize(m_window, &w, &h); }

float Window::ContentScale() const
{
    float x = 1.0f, y = 1.0f;
    glfwGetWindowContentScale(m_window, &x, &y);
    return x > 0.0f ? x : 1.0f;
}

} // namespace BE
