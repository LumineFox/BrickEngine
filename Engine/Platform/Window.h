// =============================================================================
//  Window.h  -  The OS window (GLFW).  Same code on Linux and Windows; the
//  OS-specific parts are in Platform/<OS>/<OS>Windowing.cpp.  The graphics API
//  side (OpenGL context or Vulkan surface, vsync, showing frames) belongs to the
//  GraphicsDevice passed to Create - see Graphics/GraphicsDevice.h.
// =============================================================================
#pragma once
#include <string>

struct GLFWwindow;

namespace BE {
struct ProjectSettings;
class GraphicsDevice;

class Window {
public:
    bool Create(const std::string& title, int width, int height, const ProjectSettings& settings, GraphicsDevice& device);
    void Destroy();

    bool ShouldClose() const;
    void SetShouldClose(bool close);
    void PollEvents();
    void SetTitle(const std::string& title);
    void GetFramebufferSize(int& w, int& h) const;
    float ContentScale() const;              // 1.0 normal, 2.0 on a 200% display

    GLFWwindow* Handle() const { return m_window; }

private:
    GLFWwindow* m_window = nullptr;
};

} // namespace BE
