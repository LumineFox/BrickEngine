// OpenGLDevice.h - GraphicsDevice for OpenGL 3.3 - 4.6 (see GraphicsDevice.h)
#pragma once
#include "Graphics/GraphicsDevice.h"

namespace BE {

class OpenGLDevice final : public GraphicsDevice {
public:
    GraphicsBackend Backend() const override { return GraphicsBackend::OpenGL; }
    GLFWwindow* MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings) override;
    bool Init(GLFWwindow* window, const ProjectSettings& settings) override;
    void Shutdown() override {}
    bool BeginFrame() override { return true; }
    void EndFrame() override;
    void SetVSync(bool on) override;
    const GraphicsDeviceInfo& Info() const override { return m_info; }

private:
    GLFWwindow* m_window = nullptr;
    GraphicsDeviceInfo m_info;
};

} // namespace BE
