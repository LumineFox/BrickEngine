#include "Graphics/VulkanDevice.h"
#include "Project/ProjectSettings.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cctype>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>     // after vulkan_core.h: declares glfwCreateWindowSurface

namespace BE {
using namespace Vk;

#define VK_TRY(call, what) do { VkResult r_ = (call); if (r_ != VK_SUCCESS) return Fail(std::string(what) + " failed: " + ResultName(r_)); } while (0)

static const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";

static const char* DeviceTypeName(VkPhysicalDeviceType t)
{
    switch (t) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return "discrete GPU";
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated GPU";
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return "virtual GPU";
    case VK_PHYSICAL_DEVICE_TYPE_CPU:            return "CPU (software)";
    default:                                     return "other";
    }
}

static std::string Lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

VulkanDevice::~VulkanDevice() { Shutdown(); }

bool VulkanDevice::Fail(const std::string& message)
{
    m_error = message;
    Log::Error("Vulkan: %s", message.c_str());
    return false;
}

// ---------------------------------------------------------------------------- window
GLFWwindow* VulkanDevice::MakeWindow(const std::string& title, int width, int height, const ProjectSettings& settings)
{
    std::string err;
    if (!OpenLoader(err)) { Fail(err); return nullptr; }
    if (!glfwVulkanSupported()) { Fail("GLFW can't find a working Vulkan driver for windows"); return nullptr; }
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);          // no OpenGL context: Vulkan draws into this window
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    Platform::ApplyWindowHints(settings);
    GLFWwindow* window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window) Fail("could not create a window");
    return window;
}

// ---------------------------------------------------------------------------- startup
VulkanStartHooks& VulkanHooks() { static VulkanStartHooks h; return h; }

bool VulkanDevice::Init(GLFWwindow* window, const ProjectSettings& settings)
{
    return Init(window, settings, true);
}

bool VulkanDevice::Init(GLFWwindow* window, const ProjectSettings& settings, bool ownScreen)
{
    m_window = window;
    m_ownScreen = ownScreen;
    m_vsync = settings.vsync;
    switch (settings.vulkanVersion) {             // Project Settings > Vulkan Version
    case 1:  m_requestedVersion = VK_API_VERSION_1_3; break;
    case 2:  m_requestedVersion = VK_API_VERSION_1_2; break;
    case 3:  m_requestedVersion = VK_API_VERSION_1_1; break;
    default: m_requestedVersion = VK_API_VERSION_1_3; break;   // Automatic: the best up to 1.3
    }
    std::string err;
    if (!OpenLoader(err)) return Fail(err);
    if (!CreateInstance(settings)) return false;
    VK_TRY(glfwCreateWindowSurface(m_instance, window, nullptr, &m_surface), "Creating the window surface");
    if (!PickGpu(settings)) return false;
    if (!CreateDevice()) return false;
    if (!ownScreen) {
        Log::Info("Vulkan %s on %s (%s) | %s%s", m_info.api.c_str(), m_info.deviceName.c_str(), m_info.deviceType.c_str(),
                  m_info.driver.c_str(), m_validation ? " | validation layer on" : "");
        return true;
    }
    if (!CreateSwapchain()) return false;
    if (!CreateFrames()) return false;
    Log::Info("Vulkan %s on %s (%s) | %s | %s, %u screen images, vsync %s%s",
              m_info.api.c_str(), m_info.deviceName.c_str(), m_info.deviceType.c_str(), m_info.driver.c_str(),
              m_format == VK_FORMAT_B8G8R8A8_UNORM ? "BGRA8" : m_format == VK_FORMAT_R8G8B8A8_UNORM ? "RGBA8" : "other format",
              (unsigned)m_images.size(), m_vsync ? "on" : "off", m_validation ? " | validation layer on" : "");
    return true;
}

bool VulkanDevice::CreateInstance(const ProjectSettings& settings)
{
    uint32_t loaderVersion = VK_API_VERSION_1_0;
    if (vkEnumerateInstanceVersion) vkEnumerateInstanceVersion(&loaderVersion);
    if (loaderVersion < VK_API_VERSION_1_1)
        return Fail("the Vulkan loader only supports 1.0 (Brick Engine needs 1.1) - update your graphics driver");
    uint32_t instanceVersion = std::min(loaderVersion, m_requestedVersion);

    // Extensions GLFW needs for windows on this system (X11 / Wayland / Win32)
    uint32_t glfwCount = 0;
    const char** glfwExts = glfwGetRequiredInstanceExtensions(&glfwCount);
    if (!glfwExts) return Fail("GLFW reports no Vulkan window support on this system");
    std::vector<const char*> exts(glfwExts, glfwExts + glfwCount);

    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> available(n);
    vkEnumerateInstanceExtensionProperties(nullptr, &n, available.data());
    auto hasExt = [&](const char* name) {
        for (auto& e : available) if (std::strcmp(e.extensionName, name) == 0) return true;
        return false;
    };

    // Validation layer: on with "GPU Messages" when it's installed (it's part of the Vulkan SDK /
    // the vulkan-validationlayers package), or forced with BRICK_VULKAN_VALIDATION=1/0
    bool wantValidation = settings.gpuMessages;
    if (const char* v = std::getenv("BRICK_VULKAN_VALIDATION")) wantValidation = std::atoi(v) != 0;
    if (wantValidation) {
        vkEnumerateInstanceLayerProperties(&n, nullptr);
        std::vector<VkLayerProperties> layers(n);
        vkEnumerateInstanceLayerProperties(&n, layers.data());
        for (auto& l : layers) if (std::strcmp(l.layerName, kValidationLayer) == 0) m_validation = true;
        if (!m_validation) Log::Info("Vulkan: the validation layer isn't installed - GPU messages are off (Debian: sudo apt install vulkan-validationlayers)");
    }
    bool debugUtils = m_validation && hasExt(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (debugUtils) exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    VkApplicationInfo app { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = settings.productName.empty() ? "Brick Engine" : settings.productName.c_str();
    app.applicationVersion = 1;
    app.pEngineName = "Brick Engine";
    app.engineVersion = 1;
    app.apiVersion = instanceVersion;

    VkInstanceCreateInfo ci { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = (uint32_t)exts.size();
    ci.ppEnabledExtensionNames = exts.data();
    if (m_validation) { ci.enabledLayerCount = 1; ci.ppEnabledLayerNames = &kValidationLayer; }

    // Messages during vkCreateInstance itself go to the same place
    VkDebugUtilsMessengerCreateInfoEXT dbg { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
    dbg.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    dbg.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                      VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    dbg.pfnUserCallback = &VulkanDevice::OnValidationMessage;
    dbg.pUserData = this;
    if (debugUtils) ci.pNext = &dbg;

    VK_TRY(VulkanHooks().createInstance ? VulkanHooks().createInstance(&ci, &m_instance) : vkCreateInstance(&ci, nullptr, &m_instance),
           "Creating the Vulkan instance");
    std::string err;
    if (!LoadInstanceFunctions(m_instance, err)) return Fail(err);
    if (debugUtils && vkCreateDebugUtilsMessengerEXT)
        vkCreateDebugUtilsMessengerEXT(m_instance, &dbg, nullptr, &m_messenger);
    m_apiVersion = instanceVersion;
    return true;
}

VKAPI_ATTR VkBool32 VKAPI_CALL VulkanDevice::OnValidationMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* data, void* user)
{
    auto* self = (VulkanDevice*)user;
    const char* msg = data && data->pMessage ? data->pMessage : "(no text)";
    // A depth-only pass (shadows) running a shader that also writes colour: OpenGL ignores that
    // colour too, so it's expected here, not a mistake.
    if (data && data->pMessageIdName && std::strcmp(data->pMessageIdName, "Undefined-Value-ShaderOutputNotConsumed") == 0)
        return VK_FALSE;
    if (self) self->m_validationMessages++;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) Log::Error("[Vulkan] %s", msg);
    else Log::Warn("[Vulkan] %s", msg);
    return VK_FALSE;   // never abort the call
}

// Project Settings > Graphics Card key: "", "power", "performance" or "card:VVVV:DDDD:<slot>"
static bool ParseCardKey(const std::string& key, uint32_t& vendor, uint32_t& device)
{
    if (key.rfind("card:", 0) != 0 || key.size() < 14) return false;
    vendor = (uint32_t)std::strtoul(key.substr(5, 4).c_str(), nullptr, 16);
    device = (uint32_t)std::strtoul(key.substr(10, 4).c_str(), nullptr, 16);
    return true;
}

bool VulkanDevice::PickGpu(const ProjectSettings& settings)
{
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
    if (count == 0) return Fail("no Vulkan GPU found - is your graphics driver installed?");
    std::vector<VkPhysicalDevice> gpus(count);
    vkEnumeratePhysicalDevices(m_instance, &count, gpus.data());
    if (VulkanHooks().pickGpu) {                       // VR: the GPU the headset uses, and only that one
        VkPhysicalDevice xrGpu = VK_NULL_HANDLE;
        if (VulkanHooks().pickGpu(m_instance, &xrGpu) == VK_SUCCESS && xrGpu) gpus = { xrGpu };
    }

    uint32_t wantVendor = 0, wantDevice = 0;
    bool wantCard = ParseCardKey(settings.graphicsCard, wantVendor, wantDevice);
    bool powerSaving = settings.graphicsCard == "power";
    std::string wantName;
    if (const char* e = std::getenv("BRICK_VULKAN_DEVICE")) wantName = Lower(e);

    int bestScore = -1;
    std::string reasons;
    for (VkPhysicalDevice gpu : gpus) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(gpu, &p);
        auto skip = [&](const char* why) { reasons += std::string("\n  ") + p.deviceName + ": " + why; };
        if (p.apiVersion < VK_API_VERSION_1_1) { skip("only Vulkan 1.0"); continue; }

        // must draw + show images in our window
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> qf(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qn, qf.data());
        int gfx = -1, present = -1;
        for (uint32_t i = 0; i < qn; ++i) {
            VkBool32 canPresent = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, m_surface, &canPresent);
            bool isGfx = (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
            if (isGfx && canPresent) { gfx = present = (int)i; break; }   // one queue for both is best
            if (isGfx && gfx < 0) gfx = (int)i;
            if (canPresent && present < 0) present = (int)i;
        }
        if (gfx < 0) { skip("no graphics queue"); continue; }
        if (present < 0) { skip("can't show images in this window"); continue; }

        uint32_t en = 0;
        vkEnumerateDeviceExtensionProperties(gpu, nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> ext(en);
        vkEnumerateDeviceExtensionProperties(gpu, nullptr, &en, ext.data());
        bool swapchain = false;
        for (auto& e : ext) if (std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) swapchain = true;
        if (!swapchain) { skip("no swapchain support"); continue; }

        int score = 0;
        switch (p.deviceType) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   score = powerSaving ? 500 : 1000; break;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: score = powerSaving ? 1000 : 500; break;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    score = 300; break;
        case VK_PHYSICAL_DEVICE_TYPE_CPU:            score = 10; break;     // software: only if nothing else works
        default:                                     score = 100; break;
        }
        if (wantCard && p.vendorID == wantVendor && p.deviceID == wantDevice) score += 100000;
        if (!wantName.empty() && Lower(p.deviceName).find(wantName) != std::string::npos) score += 1000000;
        if (score <= bestScore) continue;
        bestScore = score;
        m_gpu = gpu;
        m_graphicsFamily = (uint32_t)gfx;
        m_presentFamily = (uint32_t)present;
        m_apiVersion = std::min(m_apiVersion, p.apiVersion);
        m_info.deviceName = p.deviceName;
        m_info.deviceType = DeviceTypeName(p.deviceType);
    }
    if (!m_gpu) return Fail("no GPU can draw into this window with Vulkan:" + reasons);
    if (wantCard) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(m_gpu, &p);
        if (p.vendorID != wantVendor || p.deviceID != wantDevice)
            Log::Warn("Vulkan: the graphics card picked in Project Settings has no Vulkan support here - using %s", p.deviceName);
    }

    // Recompute the usable version from the chosen GPU (min of loader, request and GPU)
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(m_gpu, &p);
    m_apiVersion = std::min({ m_apiVersion, p.apiVersion, m_requestedVersion });
    m_info.backend = GraphicsBackend::Vulkan;
    m_info.api = "Vulkan " + std::to_string(Major(m_apiVersion)) + "." + std::to_string(Minor(m_apiVersion));

    // Driver name + version ("NVIDIA 550.54", "Mesa 25.2")
    m_info.driver.clear();
    if (vkGetPhysicalDeviceProperties2 && p.apiVersion >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceDriverProperties drv { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES };
        VkPhysicalDeviceProperties2 p2 { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
        p2.pNext = &drv;
        vkGetPhysicalDeviceProperties2(m_gpu, &p2);
        m_info.driver = std::string(drv.driverName) + (drv.driverInfo[0] ? std::string(" ") + drv.driverInfo : "");
    }
    if (m_info.driver.empty()) m_info.driver = "driver " + std::to_string(p.driverVersion);
    return true;
}

bool VulkanDevice::CreateDevice()
{
    float priority = 1.0f;
    VkDeviceQueueCreateInfo queues[2] = {};
    uint32_t queueCount = 0;
    uint32_t families[2] = { m_graphicsFamily, m_presentFamily };
    for (uint32_t i = 0; i < (m_graphicsFamily == m_presentFamily ? 1u : 2u); ++i) {
        queues[i] = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
        queues[i].queueFamilyIndex = families[i];
        queues[i].queueCount = 1;
        queues[i].pQueuePriorities = &priority;
        queueCount++;
    }
    std::vector<const char*> exts = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };

    // OpenGL-style lines: plain Vulkan lines are drawn as thin rectangles, which leave
    // gaps and dropouts on long lines that cross the camera (the editor grid). The
    // line_rasterization extension (core-ish in Vulkan 1.4) offers GL's Bresenham rule.
    uint32_t extCount = 0;
    vkEnumerateDeviceExtensionProperties(m_gpu, nullptr, &extCount, nullptr);
    std::vector<VkExtensionProperties> available(extCount);
    vkEnumerateDeviceExtensionProperties(m_gpu, nullptr, &extCount, available.data());
    const char* lineExt = nullptr;
    for (const char* want : { "VK_EXT_line_rasterization", "VK_KHR_line_rasterization" }) {
        for (auto& e : available) if (std::strcmp(e.extensionName, want) == 0) { lineExt = want; break; }
        if (lineExt) break;
    }
    // Same layout for the KHR and EXT versions
    VkPhysicalDeviceLineRasterizationFeaturesEXT lineFeatures { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT };
    m_bresenhamLines = false;
    if (lineExt && vkGetPhysicalDeviceFeatures2) {
        VkPhysicalDeviceFeatures2 f2 { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
        f2.pNext = &lineFeatures;
        vkGetPhysicalDeviceFeatures2(m_gpu, &f2);
        if (lineFeatures.bresenhamLines) {
            m_bresenhamLines = true;
            exts.push_back(lineExt);
            lineFeatures = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT };
            lineFeatures.bresenhamLines = VK_TRUE;    // only what we use
        }
    }
    // Turn on the optional features the renderer uses when this GPU has them:
    // wireframe (fillModeNonSolid), anisotropic filtering, lines wider than 1 pixel
    VkPhysicalDeviceFeatures have {};
    vkGetPhysicalDeviceFeatures(m_gpu, &have);
    VkPhysicalDeviceFeatures features {};
    features.fillModeNonSolid  = have.fillModeNonSolid;
    features.samplerAnisotropy = have.samplerAnisotropy;
    features.wideLines         = have.wideLines;
    features.shaderClipDistance = have.shaderClipDistance;   // off-screen clipping, see VulkanGLShader.h
    m_features = features;
    vkGetPhysicalDeviceProperties(m_gpu, &m_properties);

    VkDeviceCreateInfo ci { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    ci.queueCreateInfoCount = queueCount;
    ci.pQueueCreateInfos = queues;
    ci.enabledExtensionCount = (uint32_t)exts.size();
    ci.ppEnabledExtensionNames = exts.data();
    if (m_bresenhamLines) ci.pNext = &lineFeatures;
    ci.pEnabledFeatures = &features;
    if (m_validation) { ci.enabledLayerCount = 1; ci.ppEnabledLayerNames = &kValidationLayer; }   // for old loaders
    VK_TRY(VulkanHooks().createDevice ? VulkanHooks().createDevice(m_gpu, &ci, &m_device) : vkCreateDevice(m_gpu, &ci, nullptr, &m_device),
           "Creating the Vulkan device");
    std::string err;
    if (!LoadDeviceFunctions(m_device, err)) return Fail(err);
    vkGetDeviceQueue(m_device, m_graphicsFamily, 0, &m_graphicsQueue);
    vkGetDeviceQueue(m_device, m_presentFamily, 0, &m_presentQueue);
    return true;
}

// ---------------------------------------------------------------------------- swapchain
VkPresentModeKHR VulkanDevice::PickPresentMode(VkPhysicalDevice gpu, VkSurfaceKHR surface, bool sync, bool neverWait, const char** name)
{
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &n, nullptr);
    std::vector<VkPresentModeKHR> modes(n);
    vkGetPhysicalDeviceSurfacePresentModesKHR(gpu, surface, &n, modes.data());
    auto has = [&](VkPresentModeKHR m) { return std::find(modes.begin(), modes.end(), m) != modes.end(); };
    const bool mailbox = has(VK_PRESENT_MODE_MAILBOX_KHR), immediate = has(VK_PRESENT_MODE_IMMEDIATE_KHR);
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;          // (always there)
    const char* what = "VSync (no triple buffering on this GPU / desktop)";
#if defined(__ANDROID__)
    if (sync && !neverWait) { if (name) *name = "VSync"; return mode; }   // phones: drawing unseen frames empties the battery
#endif
    if (neverWait) mode = mailbox ? VK_PRESENT_MODE_MAILBOX_KHR : immediate ? VK_PRESENT_MODE_IMMEDIATE_KHR : mode;
    else if (sync) mode = mailbox ? VK_PRESENT_MODE_MAILBOX_KHR : mode;
    else           mode = immediate ? VK_PRESENT_MODE_IMMEDIATE_KHR : mailbox ? VK_PRESENT_MODE_MAILBOX_KHR : mode;
    if (mode == VK_PRESENT_MODE_MAILBOX_KHR) what = "triple buffering";
    if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR) what = "off";
    if (name) *name = what;
    return mode;
}

// Triple buffering needs three: one on screen, the newest finished one waiting, one being drawn
uint32_t VulkanDevice::ScreenImageCount(const VkSurfaceCapabilitiesKHR& caps, VkPresentModeKHR mode)
{
    uint32_t count = caps.minImageCount + 1;
    if (mode == VK_PRESENT_MODE_MAILBOX_KHR) count = std::max(count, 3u);
    if (caps.maxImageCount > 0) count = std::min(count, caps.maxImageCount);
    return count;
}

bool VulkanDevice::CreateSwapchain()
{
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(m_window, &fbw, &fbh);
    if (fbw <= 0 || fbh <= 0) return false;       // minimized: try again next frame

    VkSurfaceCapabilitiesKHR caps;
    VK_TRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_gpu, m_surface, &caps), "Reading the window's surface");

    // Pick the screen format once: 8-bit BGRA/RGBA, not sRGB. That matches OpenGL's default
    // framebuffer, so shaders (which write gamma-corrected colors) look the same on both.
    if (m_format == VK_FORMAT_UNDEFINED) {
        uint32_t n = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, m_surface, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(n);
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, m_surface, &n, formats.data());
        if (formats.empty()) return Fail("the window offers no image formats");
        VkSurfaceFormatKHR chosen = formats[0];
        for (auto f : formats)
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { chosen = f; break; }
        if (chosen.format == VK_FORMAT_UNDEFINED) chosen.format = VK_FORMAT_B8G8R8A8_UNORM;   // "anything goes"
        m_format = chosen.format;
        m_colorSpace = chosen.colorSpace;
    }

    const VkPresentModeKHR mode = PickPresentMode(m_gpu, m_surface, m_vsync, false);

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {              // the window lets us choose (Wayland)
        extent.width  = std::clamp((uint32_t)fbw, caps.minImageExtent.width,  caps.maxImageExtent.width);
        extent.height = std::clamp((uint32_t)fbh, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
#if defined(__ANDROID__)
    // Android reports the screen in its natural (often portrait) orientation. Frames are made the size of the
    // window as the player holds the phone, and the system turns them (IDENTITY below)
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) {
        extent.width  = std::clamp((uint32_t)fbw, caps.minImageExtent.width,  caps.maxImageExtent.width);
        extent.height = std::clamp((uint32_t)fbh, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
#endif
    if (extent.width == 0 || extent.height == 0) return false;

    const uint32_t imageCount = ScreenImageCount(caps, mode);

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (VkCompositeAlphaFlagBitsKHR a : { VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                                           VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR })
        if (caps.supportedCompositeAlpha & a) { alpha = a; break; }

    VkSwapchainCreateInfoKHR ci { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = m_surface;
    ci.minImageCount = imageCount;
    ci.imageFormat = m_format;
    ci.imageColorSpace = m_colorSpace;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;   // screenshots later
    uint32_t families[2] = { m_graphicsFamily, m_presentFamily };
    if (m_graphicsFamily != m_presentFamily) {
        ci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        ci.queueFamilyIndexCount = 2;
        ci.pQueueFamilyIndices = families;
    } else {
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    ci.preTransform = caps.currentTransform;
#if defined(__ANDROID__)
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
#endif
    ci.compositeAlpha = alpha;
    ci.presentMode = mode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = m_swapchain;                 // lets the driver reuse memory while resizing

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VK_TRY(vkCreateSwapchainKHR(m_device, &ci, nullptr, &swapchain), "Creating the swapchain");
    DestroySwapchainParts();                       // the old images' views/framebuffers (the GPU is idle here)
    if (m_swapchain) vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
    m_swapchain = swapchain;
    m_extent = extent;
    m_madeForW = fbw; m_madeForH = fbh;            // (compare with these, not m_extent: a size the GPU can't do would rebuild every frame)

    uint32_t n = 0;
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &n, nullptr);
    m_images.resize(n);
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &n, m_images.data());

    // The screen render pass: clear, draw, then hand the image to the window. Made once - it
    // only depends on the format, so pipelines built against it keep working after a resize.
    if (!m_renderPass) {
        VkAttachmentDescription color {};
        color.format = m_format;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        VkAttachmentReference ref { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub {};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;
        VkSubpassDependency dep {};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.srcAccessMask = 0;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo rp { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
        rp.attachmentCount = 1;
        rp.pAttachments = &color;
        rp.subpassCount = 1;
        rp.pSubpasses = &sub;
        rp.dependencyCount = 1;
        rp.pDependencies = &dep;
        VK_TRY(vkCreateRenderPass(m_device, &rp, nullptr, &m_renderPass), "Creating the screen render pass");
    }

    m_views.resize(n);
    m_framebuffers.resize(n);
    m_renderDone.resize(n);
    m_imageInUse.assign(n, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < n; ++i) {
        VkImageViewCreateInfo vi { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = m_images[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = m_format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VK_TRY(vkCreateImageView(m_device, &vi, nullptr, &m_views[i]), "Creating a screen image view");

        VkFramebufferCreateInfo fi { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        fi.renderPass = m_renderPass;
        fi.attachmentCount = 1;
        fi.pAttachments = &m_views[i];
        fi.width = extent.width;
        fi.height = extent.height;
        fi.layers = 1;
        VK_TRY(vkCreateFramebuffer(m_device, &fi, nullptr, &m_framebuffers[i]), "Creating a screen framebuffer");

        VkSemaphoreCreateInfo si { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VK_TRY(vkCreateSemaphore(m_device, &si, nullptr, &m_renderDone[i]), "Creating a semaphore");
    }
    m_swapchainDirty = false;
    return true;
}

void VulkanDevice::DestroySwapchainParts()
{
    for (VkFramebuffer f : m_framebuffers) if (f) vkDestroyFramebuffer(m_device, f, nullptr);
    for (VkImageView v : m_views) if (v) vkDestroyImageView(m_device, v, nullptr);
    for (VkSemaphore s : m_renderDone) if (s) vkDestroySemaphore(m_device, s, nullptr);
    m_framebuffers.clear();
    m_views.clear();
    m_renderDone.clear();
    m_imageInUse.clear();
    m_images.clear();
}

bool VulkanDevice::RecreateSwapchain()
{
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(m_window, &fbw, &fbh);
    if (fbw <= 0 || fbh <= 0) return false;       // minimized
    vkDeviceWaitIdle(m_device);
    return CreateSwapchain();
}

bool VulkanDevice::CreateFrames()
{
    for (Frame& f : m_frames) {
        VkCommandPoolCreateInfo pi { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pi.queueFamilyIndex = m_graphicsFamily;
        VK_TRY(vkCreateCommandPool(m_device, &pi, nullptr, &f.pool), "Creating a command pool");
        VkCommandBufferAllocateInfo ai { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        ai.commandPool = f.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VK_TRY(vkAllocateCommandBuffers(m_device, &ai, &f.cmd), "Allocating a command buffer");
        VkFenceCreateInfo fi { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;   // so the first BeginFrame doesn't wait forever
        VK_TRY(vkCreateFence(m_device, &fi, nullptr, &f.done), "Creating a fence");
        VkSemaphoreCreateInfo si { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        VK_TRY(vkCreateSemaphore(m_device, &si, nullptr, &f.imageReady), "Creating a semaphore");
    }
    return true;
}

// ---------------------------------------------------------------------------- frames
bool VulkanDevice::BeginFrame()
{
    if (!m_device || m_inFrame || !m_ownScreen) return false;

    // Window resized (or vsync changed)? Rebuild the screen images first.
    int fbw = 0, fbh = 0;
    glfwGetFramebufferSize(m_window, &fbw, &fbh);
    if (fbw <= 0 || fbh <= 0) return false;       // minimized: nothing to draw
    if (fbw != m_madeForW || fbh != m_madeForH) m_swapchainDirty = true;
    if (m_swapchainDirty && !RecreateSwapchain()) return false;

    Frame& f = m_frames[m_frame];
    vkWaitForFences(m_device, 1, &f.done, VK_TRUE, UINT64_MAX);   // the GPU is done with this frame's buffer

    VkResult r = vkAcquireNextImageKHR(m_device, m_swapchain, UINT64_MAX, f.imageReady, VK_NULL_HANDLE, &m_imageIndex);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { m_swapchainDirty = true; return false; }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { Fail(std::string("Getting a screen image failed: ") + ResultName(r)); return false; }
#if defined(__ANDROID__)
    // Android says SUBOPTIMAL on every frame while the picture isn't pre-rotated (landscape on a phone whose
    // screen is portrait): the system rotates it. Rebuilding the swapchain for that every frame would wreck the
    // frame rate - only OUT_OF_DATE or a size change (seen elsewhere) rebuild it.
    (void)0;
#else
    if (r == VK_SUBOPTIMAL_KHR) m_swapchainDirty = true;          // still fine to draw this one
#endif

    // An older frame may still be drawing into this exact image
    if (m_imageInUse[m_imageIndex]) vkWaitForFences(m_device, 1, &m_imageInUse[m_imageIndex], VK_TRUE, UINT64_MAX);
    m_imageInUse[m_imageIndex] = f.done;
    vkResetFences(m_device, 1, &f.done);

    vkResetCommandBuffer(f.cmd, 0);
    VkCommandBufferBeginInfo bi { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(f.cmd, &bi);

    VkClearValue clear {};
    clear.color = m_clear;
    VkRenderPassBeginInfo rp { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rp.renderPass = m_renderPass;
    rp.framebuffer = m_framebuffers[m_imageIndex];
    rp.renderArea = { { 0, 0 }, m_extent };
    rp.clearValueCount = 1;
    rp.pClearValues = &clear;
    vkCmdBeginRenderPass(f.cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport vp { 0.0f, 0.0f, (float)m_extent.width, (float)m_extent.height, 0.0f, 1.0f };
    VkRect2D scissor { { 0, 0 }, m_extent };
    vkCmdSetViewport(f.cmd, 0, 1, &vp);
    vkCmdSetScissor(f.cmd, 0, 1, &scissor);
    m_inFrame = true;
    return true;
}

void VulkanDevice::EndFrame()
{
    if (!m_inFrame) return;
    m_inFrame = false;
    Frame& f = m_frames[m_frame];
    vkCmdEndRenderPass(f.cmd);
    vkEndCommandBuffer(f.cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &f.imageReady;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &f.cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &m_renderDone[m_imageIndex];
    VkResult r = vkQueueSubmit(m_graphicsQueue, 1, &si, f.done);
    if (r != VK_SUCCESS) Fail(std::string("Submitting the frame failed: ") + ResultName(r));

    VkPresentInfoKHR pi { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &m_renderDone[m_imageIndex];
    pi.swapchainCount = 1;
    pi.pSwapchains = &m_swapchain;
    pi.pImageIndices = &m_imageIndex;
    r = vkQueuePresentKHR(m_presentQueue, &pi);
    // SUBOPTIMAL still showed the frame (Android: every frame while not pre-rotated - see AcquireNextImage)
    if (r == VK_ERROR_OUT_OF_DATE_KHR) m_swapchainDirty = true;
#if !defined(__ANDROID__)
    else if (r == VK_SUBOPTIMAL_KHR) m_swapchainDirty = true;
#endif
    else if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) Fail(std::string("Showing the frame failed: ") + ResultName(r));

    m_frame = (m_frame + 1) % kFramesInFlight;
    m_frameNumber++;
}

void VulkanDevice::SetVSync(bool on)
{
    if (on == m_vsync) return;
    m_vsync = on;
    m_swapchainDirty = true;      // the present mode is part of the swapchain
}

// ---------------------------------------------------------------------------- shutdown
void VulkanDevice::Shutdown()
{
    if (m_device) {
        vkDeviceWaitIdle(m_device);
        for (Frame& f : m_frames) {
            if (f.imageReady) vkDestroySemaphore(m_device, f.imageReady, nullptr);
            if (f.done) vkDestroyFence(m_device, f.done, nullptr);
            if (f.pool) vkDestroyCommandPool(m_device, f.pool, nullptr);
            f = Frame();
        }
        DestroySwapchainParts();
        if (m_swapchain) vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
        if (m_renderPass) vkDestroyRenderPass(m_device, m_renderPass, nullptr);
        vkDestroyDevice(m_device, nullptr);
    }
    m_swapchain = VK_NULL_HANDLE;
    m_renderPass = VK_NULL_HANDLE;
    m_device = VK_NULL_HANDLE;
    if (m_instance) {
        if (m_surface) vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        if (m_messenger && vkDestroyDebugUtilsMessengerEXT) vkDestroyDebugUtilsMessengerEXT(m_instance, m_messenger, nullptr);
        vkDestroyInstance(m_instance, nullptr);
    }
    m_surface = VK_NULL_HANDLE;
    m_messenger = VK_NULL_HANDLE;
    m_instance = VK_NULL_HANDLE;
    m_gpu = VK_NULL_HANDLE;
}

} // namespace BE
