// Windows (Win32) window-system setup.
#if defined(_WIN32)
#include "Platform/Platform.h"
#include "Project/ProjectSettings.h"
#include "Core/Log.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

namespace BE {
namespace Platform {

void ConfigureWindowSystem(const ProjectSettings&)
{
    // Nothing to choose on Windows: GLFW always uses Win32 + WGL.
}

void ApplyWindowHints(const ProjectSettings& s)
{
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, s.windowsScaleToMonitor ? GLFW_TRUE : GLFW_FALSE);
}

void OnWindowCreated(GLFWwindow* window, const ProjectSettings& s)
{
    if (s.windowsDarkTitleBar) {
        HWND hwnd = glfwGetWin32Window(window);
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    }
    Log::Info("Window system: Win32");
}

const char* WindowSystemName() { return "Win32"; }

} // namespace Platform
} // namespace BE
#endif
