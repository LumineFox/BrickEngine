// =============================================================================
//  VulkanDevice.h  -  GraphicsDevice for Vulkan 1.1 - 1.3 (see GraphicsDevice.h)
//
//  What it sets up:
//    instance       (+ the Khronos validation layer when "GPU Messages" is on and
//                    the layer is installed: its warnings go to the Logs)
//    GPU            the one picked in Project Settings > Graphics Card, else the
//                   fastest (dedicated > integrated > software)
//    device+queues  one graphics queue, one that can present (often the same)
//    swapchain      the screen images; rebuilt automatically when the window
//                   resizes or vsync changes
//    frames         2 frames in flight (the CPU records the next frame while the
//                   GPU draws the current one), each with its own command buffer
//
//  Between BeginFrame() and EndFrame() a screen render pass is open on
//  CommandBuffer(): anything recorded there is drawn to the window.
//
//  Environment overrides (handy when testing drivers):
//    BRICK_VULKAN_VALIDATION=1 / 0    force the validation layer on / off
//    BRICK_VULKAN_DEVICE=<text>       use the first GPU whose name contains <text>
// =============================================================================
#pragma once
#include "Graphics/GraphicsDevice.h"
#include "Graphics/VulkanLoader.h"
#include <vector>

namespace BE {

// The VR door (XR/XR.cpp) sets these before the GPU starts when a headset is there: its OpenXR runtime then
// makes the Vulkan instance and device (XR_KHR_vulkan_enable2), adding what it needs, and picks the GPU the
// headset is plugged into. nullptr = the normal start.
struct VulkanStartHooks {
    VkResult (*createInstance)(const VkInstanceCreateInfo* info, VkInstance* out) = nullptr;
    VkResult (*pickGpu)(VkInstance instance, VkPhysicalDevice* out) = nullptr;
    VkResult (*createDevice)(VkPhysicalDevice gpu, const VkDeviceCreateInfo* info, VkDevice* out) = nullptr;
};
VulkanStartHooks& VulkanHooks();

class VulkanDevice final : public GraphicsDevice {
public:
    static constexpr int kFramesInFlight = 2;

    ~VulkanDevice() override;

    GraphicsBackend Backend() const override { return GraphicsBackend::Vulkan; }
    GLFWwindow* MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings) override;
    bool Init(GLFWwindow* window, const ProjectSettings& settings) override;
    // ownScreen = false: only instance, GPU, device and the window surface are made; whoever uses the
    // device (the engine renderer, VulkanGL.h) makes its own swapchains from Surface().
    bool Init(GLFWwindow* window, const ProjectSettings& settings, bool ownScreen);
    void Shutdown() override;
    bool BeginFrame() override;
    void EndFrame() override;
    void SetVSync(bool on) override;
    const GraphicsDeviceInfo& Info() const override { return m_info; }

    // ---- For code that records Vulkan commands (the renderer, tests) ----
    VkInstance       Instance() const        { return m_instance; }
    VkPhysicalDevice PhysicalDevice() const  { return m_gpu; }
    VkDevice         Device() const          { return m_device; }
    VkQueue          GraphicsQueue() const   { return m_graphicsQueue; }
    uint32_t         GraphicsQueueFamily() const { return m_graphicsFamily; }
    uint32_t         ApiVersion() const      { return m_apiVersion; }
    VkSurfaceKHR     Surface() const         { return m_surface; }
    VkQueue          PresentQueue() const    { return m_presentQueue; }
    uint32_t         PresentQueueFamily() const { return m_presentFamily; }
    GLFWwindow*      MainWindow() const      { return m_window; }
    bool             VSync() const           { return m_vsync; }
    // How a window's frames reach the screen. sync on: MAILBOX (triple buffering), else FIFO (VSync). Off: IMMEDIATE (may
    // tear), else MAILBOX. neverWait (popup windows): MAILBOX, else IMMEDIATE. name: what it is, in words (a literal).
    static VkPresentModeKHR PickPresentMode(VkPhysicalDevice gpu, VkSurfaceKHR surface, bool sync, bool neverWait, const char** name = nullptr);
    static uint32_t ScreenImageCount(const VkSurfaceCapabilitiesKHR& caps, VkPresentModeKHR mode);
    const VkPhysicalDeviceFeatures&   EnabledFeatures() const { return m_features; }
    // True when VK_KHR/EXT_line_rasterization's Bresenham lines are on (OpenGL-style 1 pixel lines)
    bool                              BresenhamLines() const { return m_bresenhamLines; }
    const VkPhysicalDeviceProperties& Properties() const      { return m_properties; }
    VkRenderPass     ScreenRenderPass() const { return m_renderPass; }   // stays the same for the device's lifetime
    VkFormat         ScreenFormat() const    { return m_format; }
    VkExtent2D       ScreenSize() const      { return m_extent; }
    VkCommandBuffer  CommandBuffer() const   { return m_frames[m_frame].cmd; }   // valid between BeginFrame and EndFrame
    uint32_t         FrameIndex() const      { return m_frame; }             // 0 .. kFramesInFlight-1
    uint64_t         FrameNumber() const     { return m_frameNumber; }
    void SetClearColor(float r, float g, float b, float a = 1.0f) { m_clear = { { r, g, b, a } }; }

    bool ValidationOn() const     { return m_validation; }
    int  ValidationMessages() const { return m_validationMessages; }   // warnings + errors reported so far
    const std::string& LastError() const { return m_error; }

private:
    bool Fail(const std::string& message);
    bool CreateInstance(const ProjectSettings& settings);
    bool PickGpu(const ProjectSettings& settings);
    bool CreateDevice();
    bool CreateSwapchain();
    void DestroySwapchainParts();
    bool RecreateSwapchain();
    bool CreateFrames();
    static VKAPI_ATTR VkBool32 VKAPI_CALL OnValidationMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT type, const VkDebugUtilsMessengerCallbackDataEXT* data, void* user);

    GLFWwindow* m_window = nullptr;
    GraphicsDeviceInfo m_info;
    std::string m_error;

    VkInstance m_instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT m_messenger = VK_NULL_HANDLE;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkPhysicalDevice m_gpu = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    uint32_t m_graphicsFamily = 0, m_presentFamily = 0;
    VkQueue m_graphicsQueue = VK_NULL_HANDLE, m_presentQueue = VK_NULL_HANDLE;
    uint32_t m_apiVersion = VK_API_VERSION_1_1;
    uint32_t m_requestedVersion = VK_API_VERSION_1_3;
    bool m_validation = false;
    bool m_ownScreen = true;
    VkPhysicalDeviceFeatures m_features {};
    bool m_bresenhamLines = false;
    VkPhysicalDeviceProperties m_properties {};
    int  m_validationMessages = 0;

    // Swapchain (the window's images)
    VkSwapchainKHR m_swapchain = VK_NULL_HANDLE;
    VkFormat m_format = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR m_colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D m_extent { 0, 0 };
    int        m_madeForW = 0, m_madeForH = 0;   // the window size the screen images were made for (they can differ: GPU limits)
    VkRenderPass m_renderPass = VK_NULL_HANDLE;
    std::vector<VkImage> m_images;
    std::vector<VkImageView> m_views;
    std::vector<VkFramebuffer> m_framebuffers;
    std::vector<VkSemaphore> m_renderDone;      // one per screen image: "drawing finished, OK to show"
    std::vector<VkFence> m_imageInUse;          // which frame's fence is still using each image
    bool m_vsync = true;
    bool m_swapchainDirty = false;

    struct Frame {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence done = VK_NULL_HANDLE;           // signalled when the GPU finished this frame
        VkSemaphore imageReady = VK_NULL_HANDLE; // signalled when the screen image can be drawn into
    };
    Frame m_frames[kFramesInFlight];
    uint32_t m_frame = 0;
    uint32_t m_imageIndex = 0;
    uint64_t m_frameNumber = 0;
    bool m_inFrame = false;
    VkClearColorValue m_clear { { 0.1f, 0.1f, 0.1f, 1.0f } };
};

} // namespace BE
