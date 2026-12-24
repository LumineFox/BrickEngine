#include "Graphics/VulkanLoader.h"
#include "Platform/Platform.h"

namespace BE {
namespace Vk {

#define BE_VK_DEFINE(name) PFN_##name name = nullptr;
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
BE_VK_GLOBAL_FUNCTIONS(BE_VK_DEFINE)
BE_VK_GLOBAL_OPTIONAL(BE_VK_DEFINE)
BE_VK_INSTANCE_FUNCTIONS(BE_VK_DEFINE)
BE_VK_INSTANCE_OPTIONAL(BE_VK_DEFINE)
BE_VK_DEVICE_FUNCTIONS(BE_VK_DEFINE)
#undef BE_VK_DEFINE

bool OpenLoader(std::string& error)
{
    if (vkGetInstanceProcAddr && vkCreateInstance) return true;
#if defined(_WIN32)
    const char* names[] = { "vulkan-1.dll" };
#else
    const char* names[] = { "libvulkan.so.1", "libvulkan.so" };
#endif
    void* lib = nullptr;
    std::string err;
    for (const char* n : names) if ((lib = Platform::OpenLibrary(n, err, false))) break;
    if (!lib) {
#if defined(_WIN32)
        error = "the Vulkan library (vulkan-1.dll) isn't installed - update your graphics driver";
#else
        error = "the Vulkan library (libvulkan.so.1) isn't installed - Debian/Ubuntu: sudo apt install libvulkan1 mesa-vulkan-drivers";
#endif
        return false;
    }
    vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)Platform::GetSymbol(lib, "vkGetInstanceProcAddr");
    if (!vkGetInstanceProcAddr) { error = "the Vulkan library is broken (no vkGetInstanceProcAddr)"; return false; }

#define BE_VK_LOAD(name) \
    name = (PFN_##name)vkGetInstanceProcAddr(nullptr, #name); \
    if (!name) { error = "Vulkan function missing: " #name; return false; }
    BE_VK_GLOBAL_FUNCTIONS(BE_VK_LOAD)
#undef BE_VK_LOAD
#define BE_VK_LOAD_OPTIONAL(name) name = (PFN_##name)vkGetInstanceProcAddr(nullptr, #name);
    BE_VK_GLOBAL_OPTIONAL(BE_VK_LOAD_OPTIONAL)
#undef BE_VK_LOAD_OPTIONAL
    return true;
}

bool LoadInstanceFunctions(VkInstance instance, std::string& error)
{
#define BE_VK_LOAD(name) \
    name = (PFN_##name)vkGetInstanceProcAddr(instance, #name); \
    if (!name) { error = "Vulkan function missing: " #name; return false; }
    BE_VK_INSTANCE_FUNCTIONS(BE_VK_LOAD)
#undef BE_VK_LOAD
#define BE_VK_LOAD_OPTIONAL(name) name = (PFN_##name)vkGetInstanceProcAddr(instance, #name);
    BE_VK_INSTANCE_OPTIONAL(BE_VK_LOAD_OPTIONAL)
#undef BE_VK_LOAD_OPTIONAL
    return true;
}

bool LoadDeviceFunctions(VkDevice device, std::string& error)
{
#define BE_VK_LOAD(name) \
    name = (PFN_##name)vkGetDeviceProcAddr(device, #name); \
    if (!name) { error = "Vulkan function missing: " #name; return false; }
    BE_VK_DEVICE_FUNCTIONS(BE_VK_LOAD)
#undef BE_VK_LOAD
    return true;
}

const char* ResultName(VkResult r)
{
    switch (r) {
#define CASE(x) case x: return #x;
    CASE(VK_SUCCESS) CASE(VK_NOT_READY) CASE(VK_TIMEOUT) CASE(VK_EVENT_SET) CASE(VK_EVENT_RESET) CASE(VK_INCOMPLETE)
    CASE(VK_ERROR_OUT_OF_HOST_MEMORY) CASE(VK_ERROR_OUT_OF_DEVICE_MEMORY) CASE(VK_ERROR_INITIALIZATION_FAILED)
    CASE(VK_ERROR_DEVICE_LOST) CASE(VK_ERROR_MEMORY_MAP_FAILED) CASE(VK_ERROR_LAYER_NOT_PRESENT)
    CASE(VK_ERROR_EXTENSION_NOT_PRESENT) CASE(VK_ERROR_FEATURE_NOT_PRESENT) CASE(VK_ERROR_INCOMPATIBLE_DRIVER)
    CASE(VK_ERROR_TOO_MANY_OBJECTS) CASE(VK_ERROR_FORMAT_NOT_SUPPORTED) CASE(VK_ERROR_FRAGMENTED_POOL)
    CASE(VK_ERROR_SURFACE_LOST_KHR) CASE(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR) CASE(VK_SUBOPTIMAL_KHR)
    CASE(VK_ERROR_OUT_OF_DATE_KHR) CASE(VK_ERROR_INCOMPATIBLE_DISPLAY_KHR) CASE(VK_ERROR_VALIDATION_FAILED_EXT)
#undef CASE
    default: return "VK_ERROR_(unknown)";
    }
}

} // namespace Vk
} // namespace BE
