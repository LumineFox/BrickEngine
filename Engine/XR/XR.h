// =============================================================================
//  XR.h  -  the engine's door for VR headsets (OpenXR).
//
//  VR itself is a plugin (Plugins/VR in the VR Interaction Lab template: the VR Rig, hands and the
//  interaction components). The plugin can't do the few things that have to happen inside the engine,
//  so the engine does them here:
//
//    1. GPU start-up   before the GPU starts, find the headset (load the OpenXR loader, make the XrInstance,
//                      ask for the headset's XrSystemId) and start the GPU the way the headset's runtime
//                      needs (Vulkan: through XR_KHR_vulkan_enable2; OpenGL: the version it asks for)
//    2. GPU access     the graphics binding for xrCreateSession, the swapchain format to use, and copying a
//                      rendered picture (an engine texture) into a headset swapchain image
//    3. Android build  (Editor/Android: the headset manifest entries and libopenxr_loader.so, when the
//                      project's Include VR Libraries is on)
//
//  When VR is used: Android games built with Include VR Libraries always try; on the PC, start the game or the
//  editor with  --VR . No headset, no runtime or no loader -> desktop mode (the plugin's mouse + keyboard rig),
//  and Status() says why.
// =============================================================================
#pragma once
#include "openxr/include/openxr/openxr.h"
#include "Graphics/GraphicsDevice.h"
#include <cstdint>
#include <string>
#include <vector>

struct GLFWwindow;

namespace BE {
namespace XR {

enum class State {
    Off,        // VR wasn't asked for
    Desktop,    // asked for, but no headset / runtime / loader: desktop mode
    Ready       // a headset is there: the VR plugin can start a session
};

// ---- the host (Editor/main.cpp) ----
// Before the GPU starts. want: --VR on the command line (Android: Include VR Libraries).
void Start(bool want, GraphicsBackend backend);
// After the GPU started (the window exists): gets the graphics binding ready. A GPU that started without the
// headset's requirements (e.g. Vulkan fell back to OpenGL) turns VR off -> Desktop.
void GpuReady(GLFWwindow* window, GraphicsDevice& device);
void Shutdown();

State              Current();
bool               Requested();               // --VR was given (Desktop = asked for, no headset)
const std::string& Status();                  // "VR: Oculus (Meta Quest 3)" / "Desktop mode: no headset found"
void               ForceDesktop(const std::string& why);   // the plugin couldn't start a session

// ---- for the VR plugin ----
XrInstance              Instance();
XrSystemId              System();
PFN_xrGetInstanceProcAddr GetProcAddr();
bool                    HasExtension(const char* name);   // enabled on the instance (e.g. XR_EXT_hand_tracking)
GraphicsBackend         Backend();
const void*             GraphicsBinding();     // for XrSessionCreateInfo::next
const std::string&      RuntimeName();
const std::string&      SystemName();

// Swapchains: which of the runtime's formats to ask for (an sRGB 8-bit colour format when there is one)
int64_t PickSwapchainFormat(const std::vector<int64_t>& offered);
// The structure type / size of one swapchain image for xrEnumerateSwapchainImages
XrStructureType SwapchainImageType();
size_t          SwapchainImageSize();
// The swapchain image's handle inside an array filled by xrEnumerateSwapchainImages (GLuint or VkImage)
uint64_t        SwapchainImageHandle(const void* images, uint32_t index);
// Copies a rendered picture (engine texture, e.g. Framebuffer::ColorTexture()) into a swapchain image.
// Call between xrWaitSwapchainImage and xrReleaseSwapchainImage. The picture keeps its bytes (it is already
// display-ready, so it goes into an sRGB image unchanged).
bool CopyToSwapchainImage(unsigned int texture, int width, int height, uint64_t image, int64_t format);

// Helper for the plugin: XrResult -> "XR_ERROR_SESSION_LOST"
std::string ResultName(XrResult r);

} // namespace XR
} // namespace BE
