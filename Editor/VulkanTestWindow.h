// VulkanTestWindow.h - "BrickEditor --vulkan-test": a window drawn entirely with Vulkan.
#pragma once

namespace BE {

// Opens a window on the Vulkan device (see Graphics/VulkanDevice.h) that draws a scrolling
// brick wall and a spinning triangle. The title shows the GPU, Vulkan version, FPS and
// validation messages. Close it or press Esc to quit.
//
// Options:  --frames N   quit by itself after N frames (for automated checks)
//           --no-vsync   run as fast as possible
// Returns 0 when everything worked and the validation layer reported nothing.
int RunVulkanTestWindow(int argc, char** argv);

// Help > Vulkan Test Window: starts it as a separate process, so a driver problem can't
// take the editor down with it.
bool LaunchVulkanTestWindow();

} // namespace BE
