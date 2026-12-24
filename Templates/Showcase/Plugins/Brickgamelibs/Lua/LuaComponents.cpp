// =============================================================================
//  LuaComponents.cpp (Brickgamelibs for Lua) - one table per built-in component.
//
//      MeshRenderers.SetColor(b, color.red)
//      Bodies.AddImpulse(b, vec3(0, 5, 0))               -- Dynamic Bone (rigidbody)
//      Lights.SetIntensity(b, 2)
//      Comps.Add(b, "BoxCollider")
//      Skins.SetBoneRotation(b, "Arm", vec3(0, 0, 45))   -- bone by name, or by index (1 = first)
//
//  Any component's Inspector field, even your own C++ scripts':
//      Comps.SetField(b, "Spinner", "Bob Height", 1.5)
//      local s = Comps.GetField(b, "Light", "Intensity")
//      print(table.concat(Comps.Fields(b, "Camera"), ", "))
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/Components.h"
#include "Scene/Brick.h"
#include "Scene/Component.h"
#include "Scene/Scene.h"
#include "Rendering/SceneSettings.h"
#include <cstring>
#include <cmath>

namespace BE {
namespace LuaLibs {

// ================== Lua value <-> FieldValue ==================
void PushFieldValue(lua_State* L, const FieldValue& v)
{
    switch (v.type) {
        case FieldValue::Bool:     lua_pushboolean(L, v.number != 0.0); break;
        case FieldValue::Number:
            if (v.integer && std::floor(v.number) == v.number) lua_pushinteger(L, (lua_Integer)v.number);
            else lua_pushnumber(L, v.number);
            break;
        case FieldValue::Text:     lua_pushstring(L, v.text.c_str()); break;
        case FieldValue::Vec2:     PushVec2(L, vec2(v.vec)); break;
        case FieldValue::Vec3:     PushVec3(L, vec3(v.vec)); break;
        case FieldValue::Vec4:     PushVec4(L, v.vec); break;
        case FieldValue::BrickRef: PushBrick(L, v.brick); break;
        default:                   lua_pushnil(L);
    }
}

FieldValue ToFieldValue(lua_State* L, int idx)
{
    idx = lua_absindex(L, idx);
    switch (lua_type(L, idx)) {
        case LUA_TBOOLEAN: return FieldValue(lua_toboolean(L, idx) != 0);
        case LUA_TNUMBER:
            if (lua_isinteger(L, idx)) return FieldValue((int)lua_tointeger(L, idx));
            return FieldValue((double)lua_tonumber(L, idx));
        case LUA_TSTRING:  return FieldValue(std::string(lua_tostring(L, idx)));
        default: break;
    }
    if (IsVec(L, idx, 2)) return FieldValue(CheckVec2(L, idx));
    if (IsVec(L, idx, 3)) return FieldValue(CheckVec3(L, idx));
    if (IsVec(L, idx, 4)) return FieldValue(CheckVec4(L, idx));
    if (IsBrick(L, idx))  return FieldValue(CheckBrick(L, idx));      // a destroyed brick -> no brick
    if (IsBrickRefMarker(L, idx)) return FieldValue(nullptr);
    return FieldValue();
}

// GetField's results: the value, plus for a dropdown its option's name as a 2nd result
static int PushFieldResult(lua_State* L, const FieldValue& v)
{
    PushFieldValue(L, v);
    if (v.type == FieldValue::Number && v.integer && !v.text.empty()) { lua_pushstring(L, v.text.c_str()); return 2; }
    return 1;
}

static const luaL_Reg kComps[] = {
    {"Has",        [](lua_State* L) { lua_pushboolean(L, Comps::Get(CheckBrick(L, 1), CheckString(L, 2)) != nullptr); return 1; }},
    {"Add",        [](lua_State* L) { lua_pushboolean(L, Comps::Add(CheckBrick(L, 1), CheckString(L, 2)) != nullptr); return 1; }},
    {"GetOrAdd",   [](lua_State* L) {
        Brick* b = CheckBrick(L, 1); std::string t = CheckString(L, 2);
        lua_pushboolean(L, Comps::Get(b, t) || Comps::Add(b, t)); return 1; }},
    {"Remove",     [](lua_State* L) { lua_pushboolean(L, Comps::Remove(CheckBrick(L, 1), CheckString(L, 2))); return 1; }},
    {"SetEnabled", [](lua_State* L) { Comps::SetEnabled(CheckBrick(L, 1), CheckString(L, 2), lua_toboolean(L, 3) != 0); return 0; }},
    {"IsEnabled",  [](lua_State* L) { Component* c = Comps::Get(CheckBrick(L, 1), CheckString(L, 2)); lua_pushboolean(L, c && c->enabled); return 1; }},
    {"SetHidden",  [](lua_State* L) { if (Component* c = Comps::Get(CheckBrick(L, 1), CheckString(L, 2))) c->SetHidden(lua_toboolean(L, 3) != 0); return 0; }},
    {"List",       [](lua_State* L) {
        std::vector<std::string> list = Comps::List(CheckBrick(L, 1));
        lua_createtable(L, (int)list.size(), 0);
        for (size_t i = 0; i < list.size(); ++i) { lua_pushstring(L, list[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); }
        return 1; }},
    {"Count",      [](lua_State* L) { lua_pushinteger(L, Comps::Count(CheckBrick(L, 1), OptBool(L, 2, true))); return 1; }},
    // Any Inspector field, by its name - built-in components, C++ scripts, Lua scripts (by script name):
    //   Comps.SetField(b, "Light", "Type", "Spot")   Comps.GetField(b, "SkinSkeleton", "Bones[1].Rotation")
    {"GetField",   [](lua_State* L) {
        std::string err;
        FieldValue v = Comps::GetField(CheckBrick(L, 1), CheckString(L, 2), CheckString(L, 3), &err, 1);
        if (!err.empty()) return luaL_error(L, "%s", err.c_str());
        return PushFieldResult(L, v); }},
    {"SetField",   [](lua_State* L) {
        if (lua_gettop(L) < 4) return luaL_error(L, "Comps.SetField(brick, component, field, value): the value is missing");
        std::string err;
        if (!Comps::SetField(CheckBrick(L, 1), CheckString(L, 2), CheckString(L, 3), ToFieldValue(L, 4), &err, 1))
            return luaL_error(L, "%s", err.c_str());
        return 0; }},
    {"HasField",   [](lua_State* L) { lua_pushboolean(L, Comps::HasField(CheckBrick(L, 1), CheckString(L, 2), CheckString(L, 3))); return 1; }},
    {"Fields",     [](lua_State* L) {
        std::vector<std::string> names = Comps::Fields(CheckBrick(L, 1), CheckString(L, 2));
        lua_createtable(L, (int)names.size(), 0);
        for (size_t i = 0; i < names.size(); ++i) { lua_pushstring(L, names[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); }
        return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kMaterials[] = {
    {"SetShader",   [](lua_State* L) { Materials::SetShader(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"SetColor",    [](lua_State* L) { Materials::SetColor(CheckBrick(L, 1), CheckVec4(L, 2), OptString(L, 3, "u_Color")); return 0; }},
    {"GetColor",    [](lua_State* L) { PushVec4(L, Materials::GetColor(CheckBrick(L, 1), OptString(L, 2, "u_Color"))); return 1; }},
    {"SetFloat",    [](lua_State* L) { Materials::SetFloat(CheckBrick(L, 1), CheckString(L, 2), CheckFloat(L, 3)); return 0; }},
    {"GetFloat",    [](lua_State* L) { lua_pushnumber(L, Materials::GetFloat(CheckBrick(L, 1), CheckString(L, 2))); return 1; }},
    {"SetVector",   [](lua_State* L) { Materials::SetVector(CheckBrick(L, 1), CheckString(L, 2), CheckVec4(L, 3)); return 0; }},
    {"SetTexture",  [](lua_State* L) { Materials::SetTexture(CheckBrick(L, 1), CheckString(L, 2), CheckString(L, 3)); return 0; }},
    {"SetBlendMode",[](lua_State* L) { Materials::SetBlendMode(CheckBrick(L, 1), (Materials::Blend)luaL_checkinteger(L, 2)); return 0; }},
    {"SetTransparencyLayer", [](lua_State* L) { Materials::SetTransparencyLayer(CheckBrick(L, 1), (int)luaL_checkinteger(L, 2)); return 0; }},
    {"SetOpacity",  [](lua_State* L) { Materials::SetOpacity(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetFile",     [](lua_State* L) { Materials::SetFile(CheckBrick(L, 1), OptString(L, 2, "")); return 0; }},
    {"GetFile",     [](lua_State* L) { lua_pushstring(L, Materials::GetFile(CheckBrick(L, 1)).c_str()); return 1; }},
    {"MakeUnique",  [](lua_State* L) { Materials::MakeUnique(CheckBrick(L, 1)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kMeshRenderers[] = {
    {"SetShape",       [](lua_State* L) { MeshRenderers::SetShape(CheckBrick(L, 1), (MeshRenderers::Shape)luaL_checkinteger(L, 2)); return 0; }},
    {"SetModel",       [](lua_State* L) { MeshRenderers::SetModel(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"SetVisible",     [](lua_State* L) { MeshRenderers::SetVisible(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"IsVisible",      [](lua_State* L) { lua_pushboolean(L, MeshRenderers::IsVisible(CheckBrick(L, 1))); return 1; }},
    {"SetCastShadows", [](lua_State* L) { MeshRenderers::SetCastShadows(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    // shortcuts to the Material (same as Materials.*)
    {"SetShader",      [](lua_State* L) { MeshRenderers::SetShader(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"SetColor",       [](lua_State* L) { MeshRenderers::SetColor(CheckBrick(L, 1), CheckVec4(L, 2), OptString(L, 3, "u_Color")); return 0; }},
    {"GetColor",       [](lua_State* L) { PushVec4(L, MeshRenderers::GetColor(CheckBrick(L, 1), OptString(L, 2, "u_Color"))); return 1; }},
    {"SetFloat",       [](lua_State* L) { MeshRenderers::SetFloat(CheckBrick(L, 1), CheckString(L, 2), CheckFloat(L, 3)); return 0; }},
    {"GetFloat",       [](lua_State* L) { lua_pushnumber(L, MeshRenderers::GetFloat(CheckBrick(L, 1), CheckString(L, 2))); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kCameras[] = {
    {"Main",            [](lua_State* L) { PushBrick(L, Cameras::MainBrick()); return 1; }},     // the main camera's brick
    {"MainBrick",       [](lua_State* L) { PushBrick(L, Cameras::MainBrick()); return 1; }},
    {"SetFieldOfView",  [](lua_State* L) { Cameras::SetFieldOfView(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"GetFieldOfView",  [](lua_State* L) { lua_pushnumber(L, Cameras::GetFieldOfView(CheckBrick(L, 1))); return 1; }},
    {"SetOrthographic", [](lua_State* L) { Cameras::SetOrthographic(CheckBrick(L, 1), lua_toboolean(L, 2) != 0, OptFloat(L, 3, 5.0f)); return 0; }},
    {"SetClipPlanes",   [](lua_State* L) { Cameras::SetClipPlanes(CheckBrick(L, 1), CheckFloat(L, 2), CheckFloat(L, 3)); return 0; }},
    {"SetBackground",   [](lua_State* L) { Cameras::SetBackground(CheckBrick(L, 1), CheckVec4(L, 2)); return 0; }},
    {"SetDepth",        [](lua_State* L) { Cameras::SetDepth(CheckBrick(L, 1), (int)luaL_checkinteger(L, 2)); return 0; }},
    // local origin, dir = Cameras.ScreenPointToRay(cam, Input.MousePosition(), screenSize)
    {"ScreenPointToRay", [](lua_State* L) {
        Ray r = Cameras::ScreenPointToRay(CheckBrick(L, 1), CheckVec2(L, 2), CheckVec2(L, 3));
        PushVec3(L, r.origin); PushVec3(L, r.direction); return 2; }},
    {"WorldToScreenPoint", [](lua_State* L) { PushVec3(L, Cameras::WorldToScreenPoint(CheckBrick(L, 1), CheckVec3(L, 2), CheckVec2(L, 3))); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kLights[] = {
    {"SetType",      [](lua_State* L) { Lights::SetType(CheckBrick(L, 1), (Lights::Type)luaL_checkinteger(L, 2)); return 0; }},
    {"SetColor",     [](lua_State* L) { Lights::SetColor(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"GetColor",     [](lua_State* L) { PushVec3(L, Lights::GetColor(CheckBrick(L, 1))); return 1; }},
    {"SetIntensity", [](lua_State* L) { Lights::SetIntensity(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"GetIntensity", [](lua_State* L) { lua_pushnumber(L, Lights::GetIntensity(CheckBrick(L, 1))); return 1; }},
    {"SetRange",     [](lua_State* L) { Lights::SetRange(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetSpotAngle", [](lua_State* L) { Lights::SetSpotAngle(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"GetSpotAngle", [](lua_State* L) { lua_pushnumber(L, Lights::GetSpotAngle(CheckBrick(L, 1))); return 1; }},
    {"SetSpotSoftness", [](lua_State* L) { Lights::SetSpotSoftness(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetShadows",   [](lua_State* L) { Lights::SetShadows(CheckBrick(L, 1), lua_toboolean(L, 2) != 0, OptFloat(L, 3, 0.85f)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kBodies[] = {
    {"GetVelocity",  [](lua_State* L) { PushVec3(L, Bodies::GetVelocity(CheckBrick(L, 1))); return 1; }},
    {"SetVelocity",  [](lua_State* L) { Bodies::SetVelocity(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"AddForce",     [](lua_State* L) { Bodies::AddForce(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"AddImpulse",   [](lua_State* L) { Bodies::AddImpulse(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"Stop",         [](lua_State* L) { Bodies::Stop(CheckBrick(L, 1)); return 0; }},
    {"SetMass",      [](lua_State* L) { Bodies::SetMass(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"GetMass",      [](lua_State* L) { lua_pushnumber(L, Bodies::GetMass(CheckBrick(L, 1))); return 1; }},
    {"SetDrag",      [](lua_State* L) { Bodies::SetDrag(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetGravity",   [](lua_State* L) { Bodies::SetGravity(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"SetKinematic", [](lua_State* L) { Bodies::SetKinematic(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"IsKinematic",  [](lua_State* L) { lua_pushboolean(L, Bodies::IsKinematic(CheckBrick(L, 1))); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kColliders[] = {
    {"SetTrigger",      [](lua_State* L) { Colliders::SetTrigger(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"IsTrigger",       [](lua_State* L) { lua_pushboolean(L, Colliders::IsTrigger(CheckBrick(L, 1))); return 1; }},
    {"SetBounciness",   [](lua_State* L) { Colliders::SetBounciness(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetFriction",     [](lua_State* L) { Colliders::SetFriction(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetCenter",       [](lua_State* L) { Colliders::SetCenter(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"SetBoxSize",      [](lua_State* L) { Colliders::SetBoxSize(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"SetSphereRadius", [](lua_State* L) { Colliders::SetSphereRadius(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"GetWorldBounds",  [](lua_State* L) {      // local lo, hi = Colliders.GetWorldBounds(b)
        vec3 lo(0.0f), hi(0.0f); Colliders::GetWorldBounds(CheckBrick(L, 1), lo, hi);
        PushVec3(L, lo); PushVec3(L, hi); return 2; }},
    {"Overlaps",        [](lua_State* L) { lua_pushboolean(L, Colliders::Overlaps(CheckBrick(L, 1), CheckBrick(L, 2))); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kScenes[] = {
    {"HasSettings",        [](lua_State* L) { lua_pushboolean(L, Scenes::Settings() != nullptr); return 1; }},
    {"SetSkybox",          [](lua_State* L) { Scenes::SetSkybox(lua_toboolean(L, 1) != 0); return 0; }},
    {"SetSkyValue",        [](lua_State* L) {      // a color/vector, or a number
        vec4 v = lua_type(L, 2) == LUA_TNUMBER ? vec4((float)lua_tonumber(L, 2), 0, 0, 0) : CheckVec4(L, 2);
        Scenes::SetSkyValue(CheckString(L, 1), v); return 0; }},
    {"SetBackground",      [](lua_State* L) { Scenes::SetBackground(CheckVec4(L, 1)); return 0; }},
    {"SetAmbient",         [](lua_State* L) { Scenes::SetAmbient(CheckVec3(L, 1), OptFloat(L, 2, 1.0f)); return 0; }},
    {"SetAmbientGradient", [](lua_State* L) { Scenes::SetAmbientGradient(CheckVec3(L, 1), CheckVec3(L, 2), CheckVec3(L, 3)); return 0; }},
    {"SetFog",             [](lua_State* L) { Scenes::SetFog(lua_toboolean(L, 1) != 0, OptVec3(L, 2, vec3(0.6f, 0.65f, 0.7f)), OptFloat(L, 3, 0.02f)); return 0; }},
    {"SetLinearFog",       [](lua_State* L) { Scenes::SetLinearFog(CheckFloat(L, 1), CheckFloat(L, 2), CheckVec3(L, 3)); return 0; }},
    {"BakeEnvironment",    [](lua_State*)   { Scenes::BakeEnvironment(); return 0; }},
    {"SetPostProcessing",  [](lua_State* L) { Scenes::SetPostProcessing(lua_toboolean(L, 1) != 0); return 0; }},
    {"SetBloom",           [](lua_State* L) { Scenes::SetBloom(lua_toboolean(L, 1) != 0, OptFloat(L, 2, 0.7f)); return 0; }},
    {"SetVignette",        [](lua_State* L) { Scenes::SetVignette(lua_toboolean(L, 1) != 0, OptFloat(L, 2, 0.35f)); return 0; }},
    {"SetDepthOfField",    [](lua_State* L) { Scenes::SetDepthOfField(lua_toboolean(L, 1) != 0, OptFloat(L, 2, 8.0f)); return 0; }},
    {"SetExposure",        [](lua_State* L) { Scenes::SetExposure(CheckFloat(L, 1)); return 0; }},
    {"SetSaturation",      [](lua_State* L) { Scenes::SetSaturation(CheckFloat(L, 1)); return 0; }},
    {"SetLook",            [](lua_State* L) { Scenes::SetLook((int)luaL_checkinteger(L, 1)); return 0; }},
    // any Scene Settings field by its name in the tab:  Scenes.Set("Bloom Intensity", 1.5)
    {"Set", [](lua_State* L) {
        if (lua_gettop(L) < 2) return luaL_error(L, "Scenes.Set(setting, value): the value is missing");
        Component* c = static_cast<Component*>(Scenes::Settings());
        if (!c) return 0;
        std::string err;
        if (!Comps::SetField(c, CheckString(L, 1), ToFieldValue(L, 2), &err, 1))
            return luaL_error(L, "Scene Settings: %s (use the name shown in the Scene Settings tab)", err.c_str());
        return 0; }},
    {"Fields", [](lua_State* L) {        // every setting name Scenes.Set / Get take
        std::vector<std::string> names = Scenes::Fields();
        lua_createtable(L, (int)names.size(), 0);
        for (size_t i = 0; i < names.size(); ++i) { lua_pushstring(L, names[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); }
        return 1; }},
    {"Get", [](lua_State* L) {
        Component* c = static_cast<Component*>(Scenes::Settings());
        if (!c) { lua_pushnil(L); return 1; }
        std::string err;
        FieldValue v = Comps::GetField(c, CheckString(L, 1), &err, 1);
        if (!err.empty()) return luaL_error(L, "Scene Settings: %s", err.c_str());
        return PushFieldResult(L, v); }},
    {nullptr, nullptr}
};

// A bone argument: its name, or its number (1 = first bone)
static std::string BoneArg(lua_State* L, Brick* b, int idx)
{
    if (lua_type(L, idx) == LUA_TNUMBER) return Skins::BoneName(b, (int)lua_tointeger(L, idx) - 1);
    return CheckString(L, idx);
}

static const luaL_Reg kSkins[] = {
    {"SetFoundation", [](lua_State* L) { Skins::SetFoundation(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"BoneCount",     [](lua_State* L) { lua_pushinteger(L, Skins::BoneCount(CheckBrick(L, 1))); return 1; }},
    {"FindBone",      [](lua_State* L) {       // number of the bone (1 = first), or nil
        int i = Skins::FindBone(CheckBrick(L, 1), CheckString(L, 2));
        if (i < 0) lua_pushnil(L); else lua_pushinteger(L, i + 1); return 1; }},
    {"BoneName",      [](lua_State* L) { lua_pushstring(L, Skins::BoneName(CheckBrick(L, 1), (int)luaL_checkinteger(L, 2) - 1).c_str()); return 1; }},
    {"GetBonePosition", [](lua_State* L) { Brick* b = CheckBrick(L, 1); PushVec3(L, Skins::GetBonePosition(b, BoneArg(L, b, 2))); return 1; }},
    {"SetBonePosition", [](lua_State* L) { Brick* b = CheckBrick(L, 1); Skins::SetBonePosition(b, BoneArg(L, b, 2), CheckVec3(L, 3)); return 0; }},
    {"GetBoneRotation", [](lua_State* L) { Brick* b = CheckBrick(L, 1); PushVec3(L, Skins::GetBoneRotation(b, BoneArg(L, b, 2))); return 1; }},
    {"SetBoneRotation", [](lua_State* L) { Brick* b = CheckBrick(L, 1); Skins::SetBoneRotation(b, BoneArg(L, b, 2), CheckVec3(L, 3)); return 0; }},
    {"RotateBone",      [](lua_State* L) { Brick* b = CheckBrick(L, 1); Skins::RotateBone(b, BoneArg(L, b, 2), CheckVec3(L, 3)); return 0; }},
    {"SetBoneScale",    [](lua_State* L) { Brick* b = CheckBrick(L, 1); Skins::SetBoneScale(b, BoneArg(L, b, 2), CheckVec3(L, 3)); return 0; }},
    {"GetBoneWorldPosition", [](lua_State* L) { Brick* b = CheckBrick(L, 1); PushVec3(L, Skins::GetBoneWorldPosition(b, BoneArg(L, b, 2))); return 1; }},
    {"ResetPose",       [](lua_State* L) { Skins::ResetPose(CheckBrick(L, 1)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kSounds[] = {
    {"Play",        [](lua_State* L) { Sounds::Play(CheckBrick(L, 1)); return 0; }},
    {"Stop",        [](lua_State* L) { Sounds::Stop(CheckBrick(L, 1)); return 0; }},
    {"Pause",       [](lua_State* L) { Sounds::Pause(CheckBrick(L, 1), OptBool(L, 2, true)); return 0; }},
    {"IsPlaying",   [](lua_State* L) { lua_pushboolean(L, Sounds::IsPlaying(CheckBrick(L, 1))); return 1; }},
    {"SetVolume",   [](lua_State* L) { Sounds::SetVolume(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetClip",     [](lua_State* L) { Sounds::SetClip(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"PlayOneShot", [](lua_State* L) { Sounds::PlayOneShot(CheckString(L, 1), OptFloat(L, 2, 1.0f)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kParticleSystems[] = {
    {"Play",      [](lua_State* L) { ParticleSystems::Play(CheckBrick(L, 1)); return 0; }},
    {"Stop",      [](lua_State* L) { ParticleSystems::Stop(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"Pause",     [](lua_State* L) { ParticleSystems::Pause(CheckBrick(L, 1)); return 0; }},
    {"Clear",     [](lua_State* L) { ParticleSystems::Clear(CheckBrick(L, 1)); return 0; }},
    {"Restart",   [](lua_State* L) { ParticleSystems::Restart(CheckBrick(L, 1)); return 0; }},
    {"Emit",      [](lua_State* L) { ParticleSystems::Emit(CheckBrick(L, 1), (int)luaL_checkinteger(L, 2)); return 0; }},
    {"EmitAt",    [](lua_State* L) { ParticleSystems::EmitAt(CheckBrick(L, 1), CheckVec3(L, 2), (int)luaL_checkinteger(L, 3)); return 0; }},
    {"IsPlaying", [](lua_State* L) { lua_pushboolean(L, ParticleSystems::IsPlaying(CheckBrick(L, 1))); return 1; }},
    {"IsAlive",   [](lua_State* L) { lua_pushboolean(L, ParticleSystems::IsAlive(CheckBrick(L, 1))); return 1; }},
    {"Count",     [](lua_State* L) { lua_pushinteger(L, ParticleSystems::Count(CheckBrick(L, 1))); return 1; }},
    {"SetEmissionRate",    [](lua_State* L) { ParticleSystems::SetEmissionRate(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetStartColor",      [](lua_State* L) { ParticleSystems::SetStartColor(CheckBrick(L, 1), CheckVec4(L, 2)); return 0; }},
    {"SetStartSize",       [](lua_State* L) { ParticleSystems::SetStartSize(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetStartSpeed",      [](lua_State* L) { ParticleSystems::SetStartSpeed(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetStartLifetime",   [](lua_State* L) { ParticleSystems::SetStartLifetime(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetGravity",         [](lua_State* L) { ParticleSystems::SetGravity(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetLooping",         [](lua_State* L) { ParticleSystems::SetLooping(CheckBrick(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"SetSimulationSpeed", [](lua_State* L) { ParticleSystems::SetSimulationSpeed(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetMaterial",        [](lua_State* L) { ParticleSystems::SetMaterial(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kAnimatedTextures[] = {
    {"Play",      [](lua_State* L) { AnimatedTextures::Play(CheckBrick(L, 1)); return 0; }},
    {"Pause",     [](lua_State* L) { AnimatedTextures::Pause(CheckBrick(L, 1)); return 0; }},
    {"Stop",      [](lua_State* L) { AnimatedTextures::Stop(CheckBrick(L, 1)); return 0; }},
    {"IsPlaying", [](lua_State* L) { lua_pushboolean(L, AnimatedTextures::IsPlaying(CheckBrick(L, 1))); return 1; }},
    {"Time",      [](lua_State* L) { lua_pushnumber(L, AnimatedTextures::Time(CheckBrick(L, 1))); return 1; }},
    {"Duration",  [](lua_State* L) { lua_pushnumber(L, AnimatedTextures::Duration(CheckBrick(L, 1))); return 1; }},
    {"SetSpeed",  [](lua_State* L) { AnimatedTextures::SetSpeed(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {"SetSource", [](lua_State* L) { AnimatedTextures::SetSource(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kAnimators[] = {
    {"SetFloat",     [](lua_State* L) { Animators::SetFloat(CheckBrick(L, 1), CheckString(L, 2), CheckFloat(L, 3)); return 0; }},
    {"SetInt",       [](lua_State* L) { Animators::SetInt(CheckBrick(L, 1), CheckString(L, 2), (int)luaL_checkinteger(L, 3)); return 0; }},
    {"SetBool",      [](lua_State* L) { Animators::SetBool(CheckBrick(L, 1), CheckString(L, 2), lua_toboolean(L, 3) != 0); return 0; }},
    {"SetTrigger",   [](lua_State* L) { Animators::SetTrigger(CheckBrick(L, 1), CheckString(L, 2)); return 0; }},
    {"GetFloat",     [](lua_State* L) { lua_pushnumber(L, Animators::GetFloat(CheckBrick(L, 1), CheckString(L, 2))); return 1; }},
    {"Play",         [](lua_State* L) { Animators::Play(CheckBrick(L, 1), CheckString(L, 2), OptFloat(L, 3, 0.0f)); return 0; }},
    {"Stop",         [](lua_State* L) { Animators::Stop(CheckBrick(L, 1)); return 0; }},
    {"CurrentState", [](lua_State* L) { lua_pushstring(L, Animators::CurrentState(CheckBrick(L, 1)).c_str()); return 1; }},
    {"SetSpeed",     [](lua_State* L) { Animators::SetSpeed(CheckBrick(L, 1), CheckFloat(L, 2)); return 0; }},
    {nullptr, nullptr}
};

void OpenComponents(lua_State* L)
{
    AddFunctions(L, "Animators", kAnimators);
    AddFunctions(L, "Sounds", kSounds);
    AddFunctions(L, "AnimatedTextures", kAnimatedTextures);
    AddFunctions(L, "ParticleSystems", kParticleSystems);
    AddFunctions(L, "Comps", kComps);
    AddFunctions(L, "Materials", kMaterials);
    SetNumber(L, "Materials", "Opaque", Materials::Opaque);
    SetNumber(L, "Materials", "Cutout", Materials::Cutout);
    SetNumber(L, "Materials", "Transparent", Materials::Transparent);
    SetNumber(L, "Materials", "Additive", Materials::Additive);
    SetNumber(L, "Materials", "Multiply", Materials::Multiply);
    AddFunctions(L, "MeshRenderers", kMeshRenderers);
    SetNumber(L, "MeshRenderers", "Cube", MeshRenderers::Cube);
    SetNumber(L, "MeshRenderers", "Sphere", MeshRenderers::Sphere);
    SetNumber(L, "MeshRenderers", "Plane", MeshRenderers::Plane);
    SetNumber(L, "MeshRenderers", "Cylinder", MeshRenderers::Cylinder);
    SetNumber(L, "MeshRenderers", "CustomModel", MeshRenderers::CustomModel);
    AddFunctions(L, "Cameras", kCameras);
    AddFunctions(L, "Lights", kLights);
    SetNumber(L, "Lights", "Directional", Lights::Directional);
    SetNumber(L, "Lights", "Point", Lights::Point);
    SetNumber(L, "Lights", "Spot", Lights::Spot);
    AddFunctions(L, "Bodies", kBodies);
    AddFunctions(L, "Colliders", kColliders);
    AddFunctions(L, "Scenes", kScenes);
    AddFunctions(L, "Skins", kSkins);
}

} // namespace LuaLibs
} // namespace BE
