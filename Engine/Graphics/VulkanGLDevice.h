// VulkanGLDevice.h - GraphicsDevice for the engine renderer on Vulkan (see VulkanGL.h).
// GraphicsDevice::Create(GraphicsBackend::Vulkan) makes one of these.
#pragma once
#include "Graphics/GraphicsDevice.h"
#include "Graphics/VulkanDevice.h"

namespace BE {

class VulkanGLDevice final : public GraphicsDevice {
public:
    ~VulkanGLDevice() override { Shutdown(); }
    GraphicsBackend Backend() const override { return GraphicsBackend::Vulkan; }
    GLFWwindow* MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings) override;
    bool Init(GLFWwindow* window, const ProjectSettings& settings) override;
    void Shutdown() override;
    bool BeginFrame() override;
    void EndFrame() override;
    void SetVSync(bool on) override;
    const GraphicsDeviceInfo& Info() const override { return m_core.Info(); }

private:
    VulkanDevice m_core;            // instance, GPU, device, window surface
    bool m_rendererUp = false;
};

} // namespace BE
