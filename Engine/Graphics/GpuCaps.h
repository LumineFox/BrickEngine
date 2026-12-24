// =============================================================================
//  GpuCaps.h  -  what the graphics card can do, found out once at startup.
//
//  Like a CPU that picks SSE or AVX at runtime, the renderer checks the GPU and
//  uses the best path it supports - you never have to think about API versions:
//
//    OpenGL 3.3   everything works (the minimum)
//    OpenGL 4.1+  shader cache: compiled shaders are saved in <user config>/Cache/ShaderCache (faster start)
//    OpenGL 4.2+  fixed-size textures (a little faster, less memory juggling)
//    OpenGL 4.3+  GPU error messages go to the Logs
//    OpenGL 4.6   (or the extension) anisotropic filtering: sharp textures at shallow angles
//
//  Project Settings > Graphics: "Automatic" picks the highest version; you can
//  pick a lower one if a driver misbehaves.
// =============================================================================
#pragma once
#include <string>
#include <vector>

namespace BE {

struct GpuCaps {
    std::string api = "OpenGL";
    int  major = 0, minor = 0;           // e.g. 4, 6
    std::string vendor, renderer, version, glsl;
    int  maxTextureSize = 0, maxSamples = 0;
    // features the renderer uses when they're there
    bool  anisotropic = false;  float maxAnisotropy = 1.0f;
    bool  shaderCache = false;           // program binaries
    bool  textureStorage = false;
    bool  debugMessages = false;
    bool  computeShaders = false;        // 4.3 (not used yet; listed so you can see it)

    // What the GPU offers (before the user's switches in Project Settings)
    bool supportsAnisotropic = false, supportsShaderCache = false, supportsTextureStorage = false, supportsDebugMessages = false;
    // Project Settings can switch a feature off if a driver has trouble with it
    void Limit(bool anisotropicOn, bool shaderCacheOn, bool textureStorageOn);

    bool AtLeast(int ma, int mi) const { return major > ma || (major == ma && minor >= mi); }
    bool HasExtension(const std::string& name) const;
    std::string VersionString() const { return api + " " + std::to_string(major) + "." + std::to_string(minor); }
    std::string FeatureSummary() const;  // "anisotropic x16, shader cache, GPU messages"

    static GpuCaps& Get();
    static void Detect();                 // after the OpenGL functions are loaded
    static void EnableDebugMessages();    // GPU errors / warnings -> Logs (when supported)

    std::vector<std::string> extensions;
};

// ---- Vulkan: what the machine supports (the Vulkan renderer itself is the next step) ----
struct VulkanInfo {
    bool available = false;
    int  major = 0, minor = 0;           // highest version usable on the best GPU (min of loader and device)
    std::string deviceName, deviceType, problem;
    // Checked one by one on the GPU (makers can leave features out, whatever the version says):
    bool dynamicRendering = false;       // draw without render pass objects (1.3 core / VK_KHR_dynamic_rendering)
    bool synchronization2 = false;       // simpler, faster barriers (1.3 core / VK_KHR_synchronization2)
    bool timelineSemaphores = false;     // (1.2 core / VK_KHR_timeline_semaphore)
    bool descriptorIndexing = false;     // big texture arrays (optional even in 1.2: VK_EXT_descriptor_indexing)
    bool pushDescriptors = false;        // VK_KHR_push_descriptor
    std::string FeatureSummary() const;
    struct Device { std::string name, type; unsigned vendorId = 0, deviceId = 0; int major = 0, minor = 0; };
    std::vector<Device> devices;         // every Vulkan GPU (names for the Graphics Card list)
    static const VulkanInfo& Probe();     // asks the Vulkan loader once (libvulkan / vulkan-1.dll)
};

// ---- Project Settings > Graphics > Graphics Card ----
// Saved as a short key: "" automatic, "power", "performance", or "card:VVVV:DDDD:<slot>"
struct GraphicsCardChoice {
    std::string key, label;
    static std::vector<GraphicsCardChoice> List();          // for the dropdown (cards found in this computer)
    static void Apply(const std::string& key);              // before glfwInit: run on that card
};

} // namespace BE
