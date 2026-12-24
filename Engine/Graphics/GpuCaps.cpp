// GpuCaps.cpp - see GpuCaps.h.
#include "Graphics/GpuCaps.h"
#include <unordered_map>
#include "Graphics/GL.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <algorithm>
#include <cstring>
#include <cstdint>

namespace BE {

GpuCaps& GpuCaps::Get() { static GpuCaps caps; return caps; }

bool GpuCaps::HasExtension(const std::string& name) const
{
    return std::find(extensions.begin(), extensions.end(), name) != extensions.end();
}

std::string GpuCaps::FeatureSummary() const
{
    std::string s;
    auto add = [&](const std::string& f) { s += (s.empty() ? "" : ", ") + f; };
    if (anisotropic) add("anisotropic x" + std::to_string((int)maxAnisotropy));
    if (shaderCache) add("shader cache");
    if (textureStorage) add("fixed textures");
    if (debugMessages) add("GPU messages");
    if (computeShaders) add("compute");
    return s.empty() ? "base features" : s;
}

void GpuCaps::Detect()
{
    GpuCaps& c = Get();
    auto str = [](GLenum e) { const GLubyte* s = glGetString(e); return s ? std::string((const char*)s) : std::string(); };
    c.vendor = str(GL_VENDOR); c.renderer = str(GL_RENDERER); c.version = str(GL_VERSION); c.glsl = str(GL_SHADING_LANGUAGE_VERSION);
    glGetIntegerv(GL_MAJOR_VERSION, &c.major);
    glGetIntegerv(GL_MINOR_VERSION, &c.minor);
    int n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    c.extensions.clear();
    for (int i = 0; i < n; ++i) if (const GLubyte* e = glGetStringi(GL_EXTENSIONS, (GLuint)i)) c.extensions.push_back((const char*)e);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &c.maxTextureSize);
    glGetIntegerv(GL_MAX_SAMPLES, &c.maxSamples);

    c.anisotropic = c.AtLeast(4, 6) || c.HasExtension("GL_EXT_texture_filter_anisotropic") || c.HasExtension("GL_ARB_texture_filter_anisotropic");
    if (c.anisotropic) { glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &c.maxAnisotropy); c.maxAnisotropy = std::min(c.maxAnisotropy, 16.0f); if (c.maxAnisotropy < 2.0f) c.anisotropic = false; }
    if ((c.AtLeast(4, 1) || c.HasExtension("GL_ARB_get_program_binary")) && glGetProgramBinary && glProgramBinary && glProgramParameteri) {
        int formats = 0;
        glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
        c.shaderCache = formats > 0;            // some drivers support the call but no formats
    }
    c.textureStorage = (c.AtLeast(4, 2) || c.HasExtension("GL_ARB_texture_storage")) && glTexStorage2D;
    c.debugMessages = (c.AtLeast(4, 3) || c.HasExtension("GL_KHR_debug")) && glDebugMessageCallback && glDebugMessageControl;
    c.computeShaders = c.AtLeast(4, 3) || c.HasExtension("GL_ARB_compute_shader");
    while (glGetError() != GL_NO_ERROR) {}      // queries above may set errors on old drivers
    c.supportsAnisotropic = c.anisotropic; c.supportsShaderCache = c.shaderCache;
    c.supportsTextureStorage = c.textureStorage; c.supportsDebugMessages = c.debugMessages;
    if (c.version.find("Brick Engine on ") != std::string::npos)      // the Vulkan renderer's GL layer
        Log::Info("GPU: %s | %s | %s", c.renderer.c_str(), c.version.substr(c.version.find(" on ") + 4).c_str(), c.FeatureSummary().c_str());
    else
        Log::Info("GPU: %s | OpenGL %d.%d | %s", c.renderer.c_str(), c.major, c.minor, c.FeatureSummary().c_str());
}

void GpuCaps::Limit(bool aniso, bool cache, bool storage)
{
    anisotropic = supportsAnisotropic && aniso;
    shaderCache = supportsShaderCache && cache;
    textureStorage = supportsTextureStorage && storage;
}

static void BRICK_GLAPI OnGpuMessage(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* message, const void*)
{
    // the same problem usually repeats every frame: show each message 3 times, then stay quiet about it
    static std::unordered_map<std::string, int> seen;
    int& count = seen[message];
    if (++count > 3) return;
    std::string text = std::string("GPU: ") + message + (count == 3 ? "  (repeats - hiding further copies)" : "");
    if (severity == GL_DEBUG_SEVERITY_HIGH || type == GL_DEBUG_TYPE_ERROR) Log::Error("%s", text.c_str());
    else if (severity == GL_DEBUG_SEVERITY_MEDIUM) Log::Warn("%s", text.c_str());
}

void GpuCaps::EnableDebugMessages()
{
    if (!Get().debugMessages) return;
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);       // reported inside the call that caused it (clearer logs)
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_LOW, 0, nullptr, GL_FALSE);          // too chatty
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
    glDebugMessageCallback(OnGpuMessage, nullptr);
}

std::string VulkanInfo::FeatureSummary() const
{
    std::string s;
    auto add = [&](bool on, const char* f) { if (on) s += (s.empty() ? "" : ", ") + std::string(f); };
    add(dynamicRendering, "dynamic rendering"); add(synchronization2, "synchronization2"); add(timelineSemaphores, "timeline semaphores");
    add(descriptorIndexing, "descriptor indexing"); add(pushDescriptors, "push descriptors");
    return s.empty() ? "base features" : s;
}

// ================================ Vulkan probe ====================================
// Just enough of the Vulkan C API to ask "which version, which GPU?" (layouts as in vulkan_core.h)
namespace {
typedef void* VkInstance; typedef void* VkPhysicalDevice; typedef int VkResult;
typedef void (*PFN_vkVoidFunction)(void);
typedef PFN_vkVoidFunction (*PFN_vkGetInstanceProcAddr)(VkInstance, const char*);
typedef VkResult (*PFN_vkEnumerateInstanceVersion)(uint32_t*);
struct VkApplicationInfo { int sType; const void* pNext; const char* pApplicationName; uint32_t applicationVersion; const char* pEngineName; uint32_t engineVersion; uint32_t apiVersion; };
struct VkInstanceCreateInfo { int sType; const void* pNext; uint32_t flags; const VkApplicationInfo* pApplicationInfo; uint32_t enabledLayerCount; const char* const* ppEnabledLayerNames; uint32_t enabledExtensionCount; const char* const* ppEnabledExtensionNames; };
typedef VkResult (*PFN_vkCreateInstance)(const VkInstanceCreateInfo*, const void*, VkInstance*);
typedef void (*PFN_vkDestroyInstance)(VkInstance, const void*);
typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t*, VkPhysicalDevice*);
typedef void (*PFN_vkGetPhysicalDeviceProperties)(VkPhysicalDevice, void*);
struct VkExtensionProperties { char extensionName[256]; uint32_t specVersion; };
typedef VkResult (*PFN_vkEnumerateDeviceExtensionProperties)(VkPhysicalDevice, const char*, uint32_t*, VkExtensionProperties*);
constexpr uint32_t MakeVersion(uint32_t ma, uint32_t mi) { return (ma << 22) | (mi << 12); }
}

const VulkanInfo& VulkanInfo::Probe()
{
    static VulkanInfo info;
    static bool done = false;
    if (done) return info;
    done = true;
#if defined(_WIN32)
    const char* names[] = { "vulkan-1.dll" };
#else
    const char* names[] = { "libvulkan.so.1", "libvulkan.so" };
#endif
    void* lib = nullptr;
    std::string err;
    for (const char* n : names) if ((lib = Platform::OpenLibrary(n, err, false))) break;
    if (!lib) { info.problem = "no Vulkan loader installed (Arch: sudo pacman -S vulkan-icd-loader + your GPU's Vulkan driver)"; return info; }
    auto getProc = (PFN_vkGetInstanceProcAddr)Platform::GetSymbol(lib, "vkGetInstanceProcAddr");
    if (!getProc) { info.problem = "broken Vulkan loader"; return info; }
    uint32_t instanceVersion = MakeVersion(1, 0);
    if (auto enumVersion = (PFN_vkEnumerateInstanceVersion)getProc(nullptr, "vkEnumerateInstanceVersion")) enumVersion(&instanceVersion);
    auto create = (PFN_vkCreateInstance)getProc(nullptr, "vkCreateInstance");
    VkApplicationInfo app { 0, nullptr, "Brick Engine", 1, "Brick Engine", 1, std::min(instanceVersion, MakeVersion(1, 3)) };
    VkInstanceCreateInfo ci { 1, nullptr, 0, &app, 0, nullptr, 0, nullptr };
    VkInstance instance = nullptr;
    if (!create || create(&ci, nullptr, &instance) != 0 || !instance) { info.problem = "Vulkan is installed but no instance could be created (no driver?)"; return info; }
    auto destroy = (PFN_vkDestroyInstance)getProc(instance, "vkDestroyInstance");
    auto enumDevices = (PFN_vkEnumeratePhysicalDevices)getProc(instance, "vkEnumeratePhysicalDevices");
    auto props = (PFN_vkGetPhysicalDeviceProperties)getProc(instance, "vkGetPhysicalDeviceProperties");
    auto enumExt = (PFN_vkEnumerateDeviceExtensionProperties)getProc(instance, "vkEnumerateDeviceExtensionProperties");
    uint32_t count = 0;
    if (enumDevices) enumDevices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    if (count) enumDevices(instance, &count, devices.data());
    static const char* types[] = { "other", "integrated GPU", "discrete GPU", "virtual GPU", "CPU (software)" };
    int bestScore = -1;
    for (VkPhysicalDevice d : devices) {
        unsigned char buf[4096] = {};                 // VkPhysicalDeviceProperties (we read the first fields)
        props(d, buf);
        uint32_t api; int type; memcpy(&api, buf, 4); memcpy(&type, buf + 16, 4);
        int score = (type == 2 ? 1000 : type == 1 ? 500 : 100) + (int)((api >> 12) & 0x3FF);
        {
            Device dev;
            dev.name = std::string((const char*)buf + 20, strnlen((const char*)buf + 20, 256));
            dev.type = type >= 0 && type <= 4 ? types[type] : "unknown";
            memcpy(&dev.vendorId, buf + 8, 4); memcpy(&dev.deviceId, buf + 12, 4);
            uint32_t v = std::min({ api, instanceVersion, MakeVersion(1, 3) });
            dev.major = (int)(v >> 22); dev.minor = (int)((v >> 12) & 0x3FF);
            if (type != 4) info.devices.push_back(dev);      // skip software (CPU) renderers in the card list
        }
        if (score <= bestScore) continue;
        bestScore = score;
        uint32_t usable = std::min({ api, instanceVersion, MakeVersion(1, 3) });
        info.major = (int)(usable >> 22); info.minor = (int)((usable >> 12) & 0x3FF);
        info.deviceName = std::string((const char*)buf + 20, strnlen((const char*)buf + 20, 256));
        info.deviceType = type >= 0 && type <= 4 ? types[type] : "unknown";
        // features, one by one: required by the core version, or offered as an extension by this GPU
        std::vector<std::string> exts;
        uint32_t n = 0;
        if (enumExt && enumExt(d, nullptr, &n, nullptr) == 0 && n) {
            std::vector<VkExtensionProperties> list(n);
            if (enumExt(d, nullptr, &n, list.data()) == 0) for (auto& e : list) exts.push_back(e.extensionName);
        }
        auto has = [&](const char* e) { return std::find(exts.begin(), exts.end(), e) != exts.end(); };
        bool v12 = usable >= MakeVersion(1, 2), v13 = usable >= MakeVersion(1, 3);
        info.dynamicRendering   = v13 || has("VK_KHR_dynamic_rendering");
        info.synchronization2   = v13 || has("VK_KHR_synchronization2");
        info.timelineSemaphores = v12 || has("VK_KHR_timeline_semaphore");
        info.descriptorIndexing = has("VK_EXT_descriptor_indexing");
        info.pushDescriptors    = has("VK_KHR_push_descriptor");
    }
    if (destroy) destroy(instance, nullptr);
    if (count == 0) { info.problem = "no Vulkan GPU found"; return info; }
    info.available = info.major > 1 || (info.major == 1 && info.minor >= 1);
    if (!info.available) info.problem = "the GPU only has Vulkan 1.0 (1.1 is the minimum)";
    return info;
}

// ================================ Graphics card choice ================================
static std::string Hex4(unsigned v) { char b[8]; snprintf(b, sizeof(b), "%04x", v & 0xFFFF); return b; }

static std::string VendorName(unsigned v)
{
    switch (v) {
    case 0x10de: return "NVIDIA"; case 0x1002: return "AMD"; case 0x8086: return "Intel";
    case 0x5143: return "Qualcomm"; case 0x13b5: return "ARM"; case 0x106b: return "Apple";
    default: return "GPU";
    }
}

std::vector<GraphicsCardChoice> GraphicsCardChoice::List()
{
    std::vector<GraphicsCardChoice> list = {
        { "", "Automatic (the fast, dedicated card when there is one)" },
        { "power", "Power saving (integrated graphics, longer battery)" },
        { "performance", "High performance (dedicated graphics card)" },
    };
    const VulkanInfo& vk = VulkanInfo::Probe();
    for (const Platform::PciGpu& g : Platform::ListGpus()) {
        std::string name, type;
        for (const auto& d : vk.devices)
            if (d.vendorId == g.vendorId && d.deviceId == g.deviceId) { name = d.name; type = d.type; }
        if (name.empty()) name = g.slot.find(':') == std::string::npos && !g.slot.empty() ? g.slot          // Windows: adapter name
                                 : VendorName(g.vendorId) + " card " + Hex4(g.vendorId) + ":" + Hex4(g.deviceId);
        if (type.empty()) type = g.vendorId == 0x8086 ? "integrated GPU" : g.primary ? "main GPU" : "extra GPU";
        list.push_back({ "card:" + Hex4(g.vendorId) + ":" + Hex4(g.deviceId) + ":" + g.slot, name + "  (" + type + ")" });
    }
    return list;
}

void GraphicsCardChoice::Apply(const std::string& key)
{
    if (key.empty()) { Platform::PreferGpu(2, nullptr); return; }     // automatic: the dedicated card if there is one
    if (key == "power") { Platform::PreferGpu(1, nullptr); return; }
    if (key == "performance") { Platform::PreferGpu(2, nullptr); return; }
    for (const Platform::PciGpu& g : Platform::ListGpus())
        if (key == "card:" + Hex4(g.vendorId) + ":" + Hex4(g.deviceId) + ":" + g.slot) { Platform::PreferGpu(0, &g); return; }
    Log::Warn("The graphics card chosen in Project Settings isn't in this computer any more - using Automatic");
    Platform::PreferGpu(2, nullptr);
}

} // namespace BE
