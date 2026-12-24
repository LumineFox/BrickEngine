// =============================================================================
//  GPU.h (Brickgamelibs) - which graphics API and graphics card the game runs on.
//
//      GPU::API()        "OpenGL" or "Vulkan"
//      GPU::Version()    "OpenGL 4.6", "Vulkan 1.3"
//      GPU::Name()       "NVIDIA GeForce RTX 4050 Laptop GPU"
//      GPU::Type()       "discrete GPU", "integrated GPU", "CPU (software)"  ("" if the API doesn't say)
//      GPU::Driver()     driver name / version
//      GPU::IsVulkan(), GPU::IsOpenGL()
//      GPU::Summary()    "OpenGL 4.6 on NVIDIA GeForce RTX 4050 Laptop GPU"
//
//      GPU::SetTripleBuffering(true);   as fast as possible, the screen shows the newest whole frame (false: may tear)
//      GPU::SetFrameRateLimit(60);      at most 60 frames per second (at least 20; 0 = no limit)
//  (Project Settings > Graphics sets both when the game starts; in the editor Stop puts them back.)
//  The graphics API itself is picked when the game starts: Project Settings > Graphics API, or the
//  player starts the game with --renderer=vulkan / --renderer=opengl.
//
//  The answers come from the graphics device the engine is drawing with right now
//  (Graphics/GraphicsDevice.h), so they're what's really in use - not just what
//  Project Settings asked for. Lua: the same names in the GPU table, e.g. GPU.Summary().
// =============================================================================
#pragma once
#include <string>

namespace BE {

struct GPU {
    static std::string API();
    static std::string Version();
    static std::string Name();
    static std::string Type();
    static std::string Driver();
    static bool IsVulkan();
    static bool IsOpenGL();
    static std::string Summary();

    // ---- Frame pacing ----
    static void SetTripleBuffering(bool on);
    static bool TripleBuffering();
    static void SetVSync(bool on);            // the older name of SetTripleBuffering
    static bool VSync();
    static void SetFrameRateLimit(int fps);   // at least 20; 0 = no limit
    static int  FrameRateLimit();
};

} // namespace BE
