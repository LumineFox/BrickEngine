// =============================================================================
//  LuaInput.cpp (Brickgamelibs for Lua) - keyboard and mouse.
//
//      if Input.GetKey(Key.W) then ... end            -- held   (Input.GetKey("W") works too)
//      if Input.GetKeyDown(Key.Space) then ... end    -- pressed this frame
//      local x, y = Input.Horizontal(), Input.Vertical()
//      local m = Input.MousePosition()                -- vec2, pixels in the Game view
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Core/Input.h"
#include <cstring>

namespace BE {
namespace LuaLibs {

static const char* kKeyNames[] = {
    "A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z",
    "Num0","Num1","Num2","Num3","Num4","Num5","Num6","Num7","Num8","Num9",
    "Space","Enter","Escape","Tab","Backspace",
    "LeftShift","LeftCtrl","LeftAlt",
    "Up","Down","Left","Right"
};
static_assert(sizeof(kKeyNames) / sizeof(kKeyNames[0]) == (size_t)Key::Count, "update kKeyNames when Key changes");

// Key.W (a number) or "W"
static Key CheckKey(lua_State* L, int idx)
{
    if (lua_type(L, idx) == LUA_TSTRING) {
        const char* s = lua_tostring(L, idx);
        for (int i = 0; i < (int)Key::Count; ++i) if (!strcmp(kKeyNames[i], s)) return (Key)i;
        luaL_argerror(L, idx, lua_pushfstring(L, "unknown key '%s' (see the Key table)", s));
    }
    lua_Integer k = luaL_checkinteger(L, idx);
    if (k < 0 || k >= (lua_Integer)Key::Count) luaL_argerror(L, idx, "unknown key");
    return (Key)k;
}

static const luaL_Reg kInput[] = {
    {"GetKey",             [](lua_State* L) { lua_pushboolean(L, Input::GetKey(CheckKey(L, 1))); return 1; }},
    {"GetKeyDown",         [](lua_State* L) { lua_pushboolean(L, Input::GetKeyDown(CheckKey(L, 1))); return 1; }},
    {"GetKeyUp",           [](lua_State* L) { lua_pushboolean(L, Input::GetKeyUp(CheckKey(L, 1))); return 1; }},
    {"GetMouseButton",     [](lua_State* L) { lua_pushboolean(L, Input::GetMouseButton((int)luaL_optinteger(L, 1, 0))); return 1; }},
    {"GetMouseButtonDown", [](lua_State* L) { lua_pushboolean(L, Input::GetMouseButtonDown((int)luaL_optinteger(L, 1, 0))); return 1; }},
    {"MousePosition",      [](lua_State* L) { PushVec2(L, Input::MousePosition()); return 1; }},
    {"MouseDelta",         [](lua_State* L) { PushVec2(L, Input::MouseDelta()); return 1; }},
    {"Horizontal",         [](lua_State* L) { lua_pushnumber(L, Input::Horizontal()); return 1; }},
    {"Vertical",           [](lua_State* L) { lua_pushnumber(L, Input::Vertical()); return 1; }},
    {nullptr, nullptr}
};

void OpenInput(lua_State* L)
{
    AddFunctions(L, "Input", kInput);
    lua_newtable(L);
    for (int i = 0; i < (int)Key::Count; ++i) { lua_pushinteger(L, i); lua_setfield(L, -2, kKeyNames[i]); }
    lua_setglobal(L, "Key");
}

} // namespace LuaLibs
} // namespace BE
