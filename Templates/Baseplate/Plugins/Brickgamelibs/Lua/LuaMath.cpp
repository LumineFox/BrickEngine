// =============================================================================
//  LuaMath.cpp (Brickgamelibs for Lua) - Mathf and Random, like the C++ ones.
//
//      local x = Mathf.Clamp(x, 0, 10)
//      local p = Mathf.Lerp(a, b, t)                  -- numbers or vectors
//      pos, vel = Mathf.SmoothDamp(pos, target, vel, 0.3, dt)
//      local n = Random.Range(1, 7)                   -- whole numbers: 1..6 (like C++)
//      local f = Random.Range(0.0, 1.0)               -- decimals: 0..1
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/Mathf.h"
#include "Brickgamelibs/Random.h"

namespace BE {
namespace LuaLibs {

static bool BothVec3(lua_State* L, int a, int b) { return IsVec(L, a, 3) || IsVec(L, b, 3); }

static const luaL_Reg kMathf[] = {
    {"Clamp",   [](lua_State* L) { lua_pushnumber(L, Mathf::Clamp(CheckFloat(L, 1), CheckFloat(L, 2), CheckFloat(L, 3))); return 1; }},
    {"Clamp01", [](lua_State* L) { lua_pushnumber(L, Mathf::Clamp01(CheckFloat(L, 1))); return 1; }},
    {"Lerp",    [](lua_State* L) {
        if (BothVec3(L, 1, 2)) PushVec3(L, Mathf::Lerp(CheckVec3(L, 1), CheckVec3(L, 2), CheckFloat(L, 3)));
        else if (IsVec(L, 1, 4)) { vec4 a = CheckVec4(L, 1), b = CheckVec4(L, 2); PushVec4(L, a + (b - a) * Mathf::Clamp01(CheckFloat(L, 3))); }
        else lua_pushnumber(L, Mathf::Lerp(CheckFloat(L, 1), CheckFloat(L, 2), CheckFloat(L, 3)));
        return 1; }},
    {"InverseLerp", [](lua_State* L) { lua_pushnumber(L, Mathf::InverseLerp(CheckFloat(L, 1), CheckFloat(L, 2), CheckFloat(L, 3))); return 1; }},
    {"Remap",   [](lua_State* L) { lua_pushnumber(L, Mathf::Remap(CheckFloat(L, 1), CheckFloat(L, 2), CheckFloat(L, 3), CheckFloat(L, 4), CheckFloat(L, 5))); return 1; }},
    {"Approximately", [](lua_State* L) { lua_pushboolean(L, Mathf::Approximately(CheckFloat(L, 1), CheckFloat(L, 2))); return 1; }},
    {"MoveTowards", [](lua_State* L) {
        if (BothVec3(L, 1, 2)) PushVec3(L, Mathf::MoveTowards(CheckVec3(L, 1), CheckVec3(L, 2), CheckFloat(L, 3)));
        else lua_pushnumber(L, Mathf::MoveTowards(CheckFloat(L, 1), CheckFloat(L, 2), CheckFloat(L, 3)));
        return 1; }},
    // pos, vel = Mathf.SmoothDamp(pos, target, vel, smoothTime, dt)   (Lua has no "&": the new velocity is returned)
    {"SmoothDamp", [](lua_State* L) {
        vec3 vel = OptVec3(L, 3, vec3(0.0f));
        vec3 p = Mathf::SmoothDamp(CheckVec3(L, 1), CheckVec3(L, 2), vel, CheckFloat(L, 4), CheckFloat(L, 5));
        PushVec3(L, p); PushVec3(L, vel); return 2; }},
    {"Repeat",   [](lua_State* L) { lua_pushnumber(L, Mathf::Repeat(CheckFloat(L, 1), CheckFloat(L, 2))); return 1; }},
    {"PingPong", [](lua_State* L) { lua_pushnumber(L, Mathf::PingPong(CheckFloat(L, 1), CheckFloat(L, 2))); return 1; }},
    {"Sign",     [](lua_State* L) { lua_pushnumber(L, Mathf::Sign(CheckFloat(L, 1))); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kRandom[] = {
    // Range(1, 7) with whole numbers = 1..6 like C++; with decimals = min..max
    {"Range", [](lua_State* L) {
        if (lua_isinteger(L, 1) && lua_isinteger(L, 2))
            lua_pushinteger(L, Random::Range((int)lua_tointeger(L, 1), (int)lua_tointeger(L, 2)));
        else lua_pushnumber(L, Random::Range(CheckFloat(L, 1), CheckFloat(L, 2)));
        return 1; }},
    {"Value",            [](lua_State* L) { lua_pushnumber(L, Random::Value()); return 1; }},
    {"Chance",           [](lua_State* L) { lua_pushboolean(L, Random::Chance(CheckFloat(L, 1))); return 1; }},
    {"InsideUnitSphere", [](lua_State* L) { PushVec3(L, Random::InsideUnitSphere()); return 1; }},
    {"OnUnitSphere",     [](lua_State* L) { PushVec3(L, Random::OnUnitSphere()); return 1; }},
    {"InsideUnitCircle", [](lua_State* L) { PushVec2(L, Random::InsideUnitCircle()); return 1; }},
    {"Color",            [](lua_State* L) { PushVec4(L, Random::Color(OptFloat(L, 1, 0.8f), OptFloat(L, 2, 0.95f))); return 1; }},
    {"Seed",             [](lua_State* L) { Random::Seed((unsigned)luaL_checkinteger(L, 1)); return 0; }},
    {nullptr, nullptr}
};

void OpenMath(lua_State* L)
{
    AddFunctions(L, "Mathf", kMathf);
    SetNumber(L, "Mathf", "PI", Mathf::PI);
    SetNumber(L, "Mathf", "Deg2Rad", Mathf::Deg2Rad);
    SetNumber(L, "Mathf", "Rad2Deg", Mathf::Rad2Deg);
    AddFunctions(L, "Random", kRandom);
}

} // namespace LuaLibs
} // namespace BE
