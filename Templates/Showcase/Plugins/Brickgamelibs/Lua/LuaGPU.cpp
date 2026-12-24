// =============================================================================
//  LuaGPU.cpp (Brickgamelibs for Lua) - the GPU table: which graphics API / card is in use.
//
//      UI.SetText("HUD/Info", GPU.Summary())      -- "OpenGL 4.6 on NVIDIA GeForce RTX 4050 Laptop GPU"
//      if GPU.IsVulkan() then ... end
//
//      GPU.SetTripleBuffering(false)   GPU.SetFrameRateLimit(60)   -- at least 20; 0 = no limit
//
//  Same names as the C++ helper (Brickgamelibs/GPU.h): API, Version, Name, Type, Driver,
//  IsVulkan, IsOpenGL, Summary, SetTripleBuffering, TripleBuffering (older names: SetVSync, VSync),
//  SetFrameRateLimit, FrameRateLimit.
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/GPU.h"

namespace BE {
namespace LuaLibs {

static int PushStr(lua_State* L, const std::string& s) { lua_pushstring(L, s.c_str()); return 1; }

static const luaL_Reg kGPU[] = {
    {"API",      [](lua_State* L) { return PushStr(L, GPU::API()); }},
    {"Version",  [](lua_State* L) { return PushStr(L, GPU::Version()); }},
    {"Name",     [](lua_State* L) { return PushStr(L, GPU::Name()); }},
    {"Type",     [](lua_State* L) { return PushStr(L, GPU::Type()); }},
    {"Driver",   [](lua_State* L) { return PushStr(L, GPU::Driver()); }},
    {"IsVulkan", [](lua_State* L) { lua_pushboolean(L, GPU::IsVulkan()); return 1; }},
    {"IsOpenGL", [](lua_State* L) { lua_pushboolean(L, GPU::IsOpenGL()); return 1; }},
    {"Summary",  [](lua_State* L) { return PushStr(L, GPU::Summary()); }},
    {"SetTripleBuffering", [](lua_State* L) { GPU::SetTripleBuffering(lua_toboolean(L, 1) != 0); return 0; }},
    {"TripleBuffering",   [](lua_State* L) { lua_pushboolean(L, GPU::TripleBuffering()); return 1; }},
    {"SetVSync",          [](lua_State* L) { GPU::SetVSync(lua_toboolean(L, 1) != 0); return 0; }},
    {"VSync",             [](lua_State* L) { lua_pushboolean(L, GPU::VSync()); return 1; }},
    {"SetFrameRateLimit", [](lua_State* L) { GPU::SetFrameRateLimit((int)luaL_checkinteger(L, 1)); return 0; }},
    {"FrameRateLimit",    [](lua_State* L) { lua_pushinteger(L, GPU::FrameRateLimit()); return 1; }},
    {nullptr, nullptr}
};

void OpenGPU(lua_State* L)
{
    AddFunctions(L, "GPU", kGPU);
}

} // namespace LuaLibs
} // namespace BE
