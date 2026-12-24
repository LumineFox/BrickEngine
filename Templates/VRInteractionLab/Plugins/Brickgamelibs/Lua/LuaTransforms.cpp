// =============================================================================
//  LuaTransforms.cpp (Brickgamelibs for Lua) - Transforms and BrickObjects.
//
//      Transforms.SetPosition(b, vec3(0, 2, 0))          -- world space
//      Transforms.Rotate(b, vec3(0, 90 * dt, 0))         -- degrees
//      b:Translate(vec3.forward * speed * dt)            -- same thing as a method
//      Transforms.SetParent(b, other)                    -- a brick under a brick
//      for i, child in ipairs(Transforms.GetChildren(b)) do ... end
//
//  How to add a function (template for your own bindings):
//      {"Name", [](lua_State* L) {
//          Brick* b = CheckBrick(L, 1);                 -- argument 1 must be a brick
//          vec3 v = CheckVec3(L, 2);                    -- argument 2 a vec3
//          PushVec3(L, SomeCppFunction(b, v));          -- push the result
//          return 1; }},                                -- number of results
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/Transforms.h"
#include "Brickgamelibs/Components.h"
#include "Scene/Brick.h"

namespace BE {
namespace LuaLibs {

static void PushBrickList(lua_State* L, const std::vector<Brick*>& list)
{
    lua_createtable(L, (int)list.size(), 0);
    for (size_t i = 0; i < list.size(); ++i) { PushBrick(L, list[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); }
}

static const luaL_Reg kTransforms[] = {
    // ---- Position ----
    {"GetPosition",      [](lua_State* L) { PushVec3(L, Transforms::GetPosition(CheckBrick(L, 1))); return 1; }},
    {"SetPosition",      [](lua_State* L) { Transforms::SetPosition(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"GetLocalPosition", [](lua_State* L) { PushVec3(L, Transforms::GetLocalPosition(CheckBrick(L, 1))); return 1; }},
    {"SetLocalPosition", [](lua_State* L) { Transforms::SetLocalPosition(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"Translate",        [](lua_State* L) { Transforms::Translate(CheckBrick(L, 1), CheckVec3(L, 2), OptBool(L, 3, true)); return 0; }},
    // ---- Rotation (degrees) ----
    {"GetRotation",      [](lua_State* L) { PushVec3(L, Transforms::GetRotation(CheckBrick(L, 1))); return 1; }},
    {"SetRotation",      [](lua_State* L) { Transforms::SetRotation(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"GetLocalRotation", [](lua_State* L) { PushVec3(L, Transforms::GetLocalRotation(CheckBrick(L, 1))); return 1; }},
    {"SetLocalRotation", [](lua_State* L) { Transforms::SetLocalRotation(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"Rotate",           [](lua_State* L) { Transforms::Rotate(CheckBrick(L, 1), CheckVec3(L, 2), OptBool(L, 3, false)); return 0; }},
    {"LookAt",           [](lua_State* L) {     // a point or another brick
        Brick* b = CheckBrick(L, 1);
        if (IsBrick(L, 2)) Transforms::LookAt(b, CheckBrick(L, 2)); else Transforms::LookAt(b, CheckVec3(L, 2));
        return 0; }},
    // ---- Scale ----
    {"GetLocalScale",    [](lua_State* L) { PushVec3(L, Transforms::GetLocalScale(CheckBrick(L, 1))); return 1; }},
    {"SetLocalScale",    [](lua_State* L) { Transforms::SetLocalScale(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"SetUniformScale",  [](lua_State* L) { Transforms::SetUniformScale(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"GetWorldScale",    [](lua_State* L) { PushVec3(L, Transforms::GetWorldScale(CheckBrick(L, 1))); return 1; }},
    // ---- Directions ----
    {"Forward",          [](lua_State* L) { PushVec3(L, Transforms::Forward(CheckBrick(L, 1))); return 1; }},
    {"Right",            [](lua_State* L) { PushVec3(L, Transforms::Right(CheckBrick(L, 1))); return 1; }},
    {"Up",               [](lua_State* L) { PushVec3(L, Transforms::Up(CheckBrick(L, 1))); return 1; }},
    // ---- Space conversion ----
    {"TransformPoint",        [](lua_State* L) { PushVec3(L, Transforms::TransformPoint(CheckBrick(L, 1), CheckVec3(L, 2))); return 1; }},
    {"InverseTransformPoint", [](lua_State* L) { PushVec3(L, Transforms::InverseTransformPoint(CheckBrick(L, 1), CheckVec3(L, 2))); return 1; }},
    {"TransformDirection",    [](lua_State* L) { PushVec3(L, Transforms::TransformDirection(CheckBrick(L, 1), CheckVec3(L, 2))); return 1; }},
    // ---- Parenting ----
    {"SetParent",        [](lua_State* L) { Transforms::SetParent(CheckBrick(L, 1), OptBrick(L, 2), OptBool(L, 3, true)); return 0; }},
    {"GetParent",        [](lua_State* L) { PushBrick(L, Transforms::GetParent(CheckBrick(L, 1))); return 1; }},
    {"GetRoot",          [](lua_State* L) { PushBrick(L, Transforms::GetRoot(CheckBrick(L, 1))); return 1; }},
    {"ChildCount",       [](lua_State* L) { lua_pushinteger(L, Transforms::ChildCount(CheckBrick(L, 1))); return 1; }},
    {"GetChild",         [](lua_State* L) { PushBrick(L, Transforms::GetChild(CheckBrick(L, 1), (int)luaL_checkinteger(L, 2) - 1)); return 1; }},  // 1 = first
    {"FindChild",        [](lua_State* L) { PushBrick(L, Transforms::FindChild(CheckBrick(L, 1), CheckString(L, 2), OptBool(L, 3, true))); return 1; }},
    {"GetChildren",      [](lua_State* L) { PushBrickList(L, Transforms::GetChildren(CheckBrick(L, 1))); return 1; }},
    {"DetachChildren",   [](lua_State* L) { Transforms::DetachChildren(CheckBrick(L, 1)); return 0; }},
    {"GetSiblingIndex",  [](lua_State* L) { lua_pushinteger(L, Transforms::GetSiblingIndex(CheckBrick(L, 1)) + 1); return 1; }},
    {"SetSiblingIndex",  [](lua_State* L) { Transforms::SetSiblingIndex(CheckBrick(L, 1), (int)luaL_checkinteger(L, 2) - 1); return 0; }},
    // ---- Misc ----
    {"Distance",         [](lua_State* L) { lua_pushnumber(L, Transforms::Distance(CheckBrick(L, 1), CheckBrick(L, 2))); return 1; }},
    {"Reset",            [](lua_State* L) { Transforms::Reset(CheckBrick(L, 1)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kBrickObjects[] = {
    {"SetActive", [](lua_State* L) { BrickObjects::SetActive(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"IsActive",  [](lua_State* L) { lua_pushboolean(L, BrickObjects::IsActive(CheckBrick(L, 1))); return 1; }},
    {"SetName",   [](lua_State* L) { BrickObjects::SetName(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"GetName",   [](lua_State* L) { lua_pushstring(L, BrickObjects::GetName(CheckBrick(L, 1)).c_str()); return 1; }},
    {"GetId",     [](lua_State* L) { lua_pushinteger(L, (lua_Integer)BrickObjects::GetId(CheckBrick(L, 1))); return 1; }},
    {"IsEmpty",   [](lua_State* L) { lua_pushboolean(L, BrickObjects::IsEmpty(CheckBrick(L, 1))); return 1; }},
    {nullptr, nullptr}
};

void OpenTransforms(lua_State* L)
{
    AddFunctions(L, "Transforms", kTransforms);
    AddFunctions(L, "BrickObjects", kBrickObjects);
}

} // namespace LuaLibs
} // namespace BE
