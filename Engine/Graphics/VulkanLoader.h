// =============================================================================
//  VulkanLoader.h  -  Vulkan functions, fetched at runtime (like GL.h does for OpenGL).
//
//  The engine doesn't link against the Vulkan library: it opens libvulkan.so.1
//  (Linux) / vulkan-1.dll (Windows) when a Vulkan device starts. So building the
//  engine needs nothing extra installed, and a PC without Vulkan still runs the
//  OpenGL path. The headers are bundled in ThirdParty/vulkan (Khronos, Apache-2.0).
//
//  The function pointers live in namespace BE::Vk (not the global namespace) so
//  they never clash with the real symbols inside the Vulkan library. In a .cpp:
//
//      #include "Graphics/VulkanLoader.h"
//      using namespace BE::Vk;
//      vkCreateInstance(&info, nullptr, &instance);
//
//  To use another Vulkan function: add it to one of the lists below.
// =============================================================================
#pragma once
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include "vulkan/vulkan_core.h"
#include <string>

// Functions that work before there is an instance
#define BE_VK_GLOBAL_FUNCTIONS(X) \
    X(vkCreateInstance) \
    X(vkEnumerateInstanceExtensionProperties) \
    X(vkEnumerateInstanceLayerProperties)
#define BE_VK_GLOBAL_OPTIONAL(X) \
    X(vkEnumerateInstanceVersion)                 /* missing on 1.0-only loaders */

// Instance functions (fetched after vkCreateInstance)
#define BE_VK_INSTANCE_FUNCTIONS(X) \
    X(vkDestroyInstance) \
    X(vkEnumeratePhysicalDevices) \
    X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceFeatures) \
    X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkEnumerateDeviceExtensionProperties) \
    X(vkCreateDevice) \
    X(vkGetDeviceProcAddr) \
    X(vkDestroySurfaceKHR) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
    X(vkGetPhysicalDeviceFormatProperties)
#define BE_VK_INSTANCE_OPTIONAL(X) \
    X(vkGetPhysicalDeviceProperties2)             /* Vulkan 1.1: driver name/version */ \
    X(vkGetPhysicalDeviceFeatures2)               /* Vulkan 1.1: optional feature structs */ \
    X(vkCreateDebugUtilsMessengerEXT)             /* only with VK_EXT_debug_utils */ \
    X(vkDestroyDebugUtilsMessengerEXT)

// Device functions (fetched after vkCreateDevice, straight from the driver = a little faster)
#define BE_VK_DEVICE_FUNCTIONS(X) \
    X(vkDestroyDevice) \
    X(vkGetDeviceQueue) \
    X(vkDeviceWaitIdle) \
    X(vkQueueSubmit) \
    X(vkQueueWaitIdle) \
    X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) \
    X(vkQueuePresentKHR) \
    X(vkCreateImageView) \
    X(vkDestroyImageView) \
    X(vkCreateRenderPass) \
    X(vkDestroyRenderPass) \
    X(vkCreateFramebuffer) \
    X(vkDestroyFramebuffer) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkFreeCommandBuffers) \
    X(vkResetCommandBuffer) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkCmdBeginRenderPass) \
    X(vkCmdEndRenderPass) \
    X(vkCmdBindPipeline) \
    X(vkCmdSetViewport) \
    X(vkCmdSetScissor) \
    X(vkCmdPushConstants) \
    X(vkCmdDraw) \
    X(vkCreateSemaphore) \
    X(vkDestroySemaphore) \
    X(vkCreateFence) \
    X(vkDestroyFence) \
    X(vkWaitForFences) \
    X(vkResetFences) \
    X(vkCreateShaderModule) \
    X(vkDestroyShaderModule) \
    X(vkCreatePipelineLayout) \
    X(vkDestroyPipelineLayout) \
    X(vkCreateGraphicsPipelines) \
    X(vkDestroyPipeline) \
    X(vkCreateBuffer) \
    X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) \
    X(vkCreateImage) \
    X(vkDestroyImage) \
    X(vkGetImageMemoryRequirements) \
    X(vkBindImageMemory) \
    X(vkAllocateMemory) \
    X(vkFreeMemory) \
    X(vkMapMemory) \
    X(vkUnmapMemory) \
    X(vkCreateSampler) \
    X(vkDestroySampler) \
    X(vkCreateDescriptorSetLayout) \
    X(vkDestroyDescriptorSetLayout) \
    X(vkCreateDescriptorPool) \
    X(vkDestroyDescriptorPool) \
    X(vkResetDescriptorPool) \
    X(vkAllocateDescriptorSets) \
    X(vkUpdateDescriptorSets) \
    X(vkResetCommandPool) \
    X(vkCmdBindDescriptorSets) \
    X(vkCmdBindVertexBuffers) \
    X(vkCmdBindIndexBuffer) \
    X(vkCmdDrawIndexed) \
    X(vkCmdPipelineBarrier) \
    X(vkCmdCopyBufferToImage) \
    X(vkCmdCopyImageToBuffer) \
    X(vkCmdCopyImage) \
    X(vkCmdBlitImage) \
    X(vkCmdClearAttachments) \
    X(vkCmdSetLineWidth)

namespace BE {
namespace Vk {

#define BE_VK_DECLARE(name) extern PFN_##name name;
extern PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;
BE_VK_GLOBAL_FUNCTIONS(BE_VK_DECLARE)
BE_VK_GLOBAL_OPTIONAL(BE_VK_DECLARE)
BE_VK_INSTANCE_FUNCTIONS(BE_VK_DECLARE)
BE_VK_INSTANCE_OPTIONAL(BE_VK_DECLARE)
BE_VK_DEVICE_FUNCTIONS(BE_VK_DECLARE)
#undef BE_VK_DECLARE

bool OpenLoader(std::string& error);            // opens the Vulkan library + global functions (safe to call again)
bool LoadInstanceFunctions(VkInstance instance, std::string& error);
bool LoadDeviceFunctions(VkDevice device, std::string& error);

const char* ResultName(VkResult result);        // "VK_ERROR_OUT_OF_DATE_KHR"
inline uint32_t Major(uint32_t version) { return VK_API_VERSION_MAJOR(version); }
inline uint32_t Minor(uint32_t version) { return VK_API_VERSION_MINOR(version); }

} // namespace Vk
} // namespace BE
