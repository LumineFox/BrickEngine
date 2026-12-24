// =============================================================================
//  VulkanGL.h  -  the engine's renderer running on Vulkan.
//
//  The renderer, editor UI and project plugins all draw through the engine's
//  OpenGL function table (Graphics/GL.h). When Project Settings > Graphics API
//  is Vulkan, that table is filled with the functions in VulkanGL.cpp instead
//  of the driver's OpenGL: every call is carried out with Vulkan.
//
//    buffers           Vulkan buffers; an update while the GPU may still read the
//                      old contents gets fresh memory (what OpenGL promises)
//    textures          Vulkan images + samplers (filtering, wrapping, mipmaps,
//                      anisotropy, shadow border colour), RGBA8 / RGBA16F / RGBA32F
//                      / depth / depth-stencil
//    framebuffers      render passes; the window gets an image of its own that's
//                      copied (upside down - OpenGL's rows start at the bottom)
//                      into the swapchain when the frame is shown
//    shaders           GLSL -> SPIR-V with glslang (VulkanGLShader.h); uniforms
//                      go into a per-frame buffer, textures into descriptor sets
//    draw state        blend / depth / cull / wireframe / vertex layout ->
//                      Vulkan pipelines, made once and reused
//    readback, blits   copies through staging buffers / vkCmdBlitImage
//
//  So existing projects, shaders and plugins run unchanged on both APIs.
// =============================================================================
#pragma once
#include <string>
#include <cstdint>

struct GLFWwindow;

namespace BE {
class VulkanDevice;

namespace VulkanGL {

bool Init(VulkanDevice& device, std::string* problem = nullptr);   // after VulkanDevice::Init(..., ownScreen = false)
void Shutdown();
bool Active();

void* GetProc(const char* name);           // the OpenGL function table (engine + ImGui's loader)

bool BeginFrame();                         // follows the window size
void SwapBuffers();                        // shows the frame (and the popup windows queued below)
void SetVSync(bool on);

// Popup windows (Editor/PopupWindows.cpp): show 'texture' in another desktop window at
// the next SwapBuffers. ForgetWindow before destroying such a window.
void PresentTexture(GLFWwindow* window, unsigned int texture);

// VR (XR/XR.cpp): the Vulkan instance / GPU / device / queue family the headset session uses, and copying a
// rendered picture (an engine texture) into a headset swapchain image (a VkImage). raw: copy the bytes as they
// are (RGBA8 into an sRGB RGBA8 image); else a blit converts. Leaves the image as a colour attachment.
bool XRHandles(void*& instance, void*& gpu, void*& device, uint32_t& queueFamily);
bool CopyToImage(unsigned int texture, uint64_t dstImage, int width, int height, bool raw);
void ForgetWindow(GLFWwindow* window);

} // namespace VulkanGL
} // namespace BE
