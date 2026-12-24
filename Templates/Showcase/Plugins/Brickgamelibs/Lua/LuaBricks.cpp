// =============================================================================
//  LuaBricks.cpp (Brickgamelibs for Lua) - Bricks, Timers and Physics.
//
//      local player = Bricks.Find("Player")
//      local ball = Bricks.SpawnShape(Bricks.Sphere, vec3(0, 5, 0), Random.Color())
//      Bricks.Destroy(ball, 3)                           -- gone after 3 seconds
//      for _, b in ipairs(Bricks.FindAll("Light")) do ... end
//
//      Timers.After(2, function() print("2 seconds later") end)
//      local id = Timers.Every(0.5, function() Shoot() end)
//      Timers.Cancel(id)
//      (a timer belongs to the script's brick: destroy the brick and its timers stop)
//
//      local hit = Physics.Raycast(origin, direction, 50)
//      if hit then print(hit.brick.name, hit.distance, hit.point, hit.normal) end
// =============================================================================
#include "Physics/CharacterController.h"
#include "Project/Quality.h"
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/Bricks.h"
#include "Brickgamelibs/Timers.h"
#include "Brickgamelibs/PhysicsQuery.h"
#include "Brickgamelibs/Components.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include <memory>
#include <vector>
#include <string>

namespace BE {
namespace LuaLibs {

static void PushBricks(lua_State* L, const std::vector<Brick*>& list)
{
    lua_createtable(L, (int)list.size(), 0);
    for (size_t i = 0; i < list.size(); ++i) { PushBrick(L, list[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); }
}

// Every brick (active) that has a component with this type name
static std::vector<Brick*> WithComponent(const std::string& type, bool firstOnly)
{
    std::vector<Brick*> out;
    if (Scene* s = Scene::Active())
        for (Brick* b : s->AllBricks())
            if (b->IsActiveInHierarchy() && Comps::Get(b, type)) { out.push_back(b); if (firstOnly) break; }
    return out;
}

static const luaL_Reg kBricks[] = {
    {"Find",         [](lua_State* L) { PushBrick(L, Bricks::Find(CheckString(L, 1))); return 1; }},
    {"FindAllNamed", [](lua_State* L) { PushBricks(L, Bricks::FindAllNamed(CheckString(L, 1))); return 1; }},
    {"FindFirst",    [](lua_State* L) { auto v = WithComponent(CheckString(L, 1), true); PushBrick(L, v.empty() ? nullptr : v[0]); return 1; }},  // by component type
    {"FindAll",      [](lua_State* L) { PushBricks(L, WithComponent(CheckString(L, 1), false)); return 1; }},
    {"Spawn",        [](lua_State* L) { PushBrick(L, Bricks::Spawn(OptString(L, 1, "Brick"), OptVec3(L, 2, vec3(0.0f)), OptBrick(L, 3))); return 1; }},
    {"SpawnShape",   [](lua_State* L) {
        PushBrick(L, Bricks::SpawnShape((Bricks::Shape)luaL_checkinteger(L, 1), OptVec3(L, 2, vec3(0.0f)), OptVec4(L, 3, vec4(1.0f)), OptBool(L, 4, true)));
        return 1; }},
    {"Clone",        [](lua_State* L) {
        Brick* original = CheckBrick(L, 1);
        PushBrick(L, lua_isnoneornil(L, 2) ? Bricks::Clone(original) : Bricks::Clone(original, CheckVec3(L, 2)));
        return 1; }},
    {"Destroy",      [](lua_State* L) { Bricks::Destroy(CheckBrick(L, 1), OptFloat(L, 2, 0.0f)); return 0; }},
    {"Translate",    [](lua_State* L) { Bricks::Translate(CheckBrick(L, 1), CheckVec3(L, 2), OptBool(L, 3, true)); return 0; }},
    {"LookAt",       [](lua_State* L) { Bricks::LookAt(CheckBrick(L, 1), CheckVec3(L, 2)); return 0; }},
    {"Distance",     [](lua_State* L) { lua_pushnumber(L, Bricks::Distance(CheckBrick(L, 1), CheckBrick(L, 2))); return 1; }},
    {"DirectionTo",  [](lua_State* L) { PushVec3(L, Bricks::DirectionTo(CheckBrick(L, 1), CheckBrick(L, 2))); return 1; }},
    {nullptr, nullptr}
};

// ---- Timers: keeps the Lua function alive until the timer is gone ----
struct LuaFunctionRef {
    lua_State* L = nullptr; uint32_t serial = 0; int ref = LUA_NOREF;
    ~LuaFunctionRef() { if (IsStateOpen(L, serial)) luaL_unref(L, LUA_REGISTRYINDEX, ref); }
};

static std::function<void()> MakeCallback(lua_State* L, int fnIdx, Brick* owner)
{
    luaL_checktype(L, fnIdx, LUA_TFUNCTION);
    lua_pushvalue(L, fnIdx);
    auto fn = std::make_shared<LuaFunctionRef>();      // built in place: a copy would unref it early
    fn->L = L;
    fn->serial = StateSerial(L);
    fn->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    uint64_t ownerId = owner ? owner->id : 0;
    return [fn, ownerId]() {
        if (!IsStateOpen(fn->L, fn->serial)) return;      // the scripts were stopped/reloaded
        lua_State* L = fn->L;
        Scene* s = Scene::Active();
        SetCurrentBrick(L, s ? s->Find(ownerId) : nullptr);
        lua_rawgeti(L, LUA_REGISTRYINDEX, fn->ref);
        SafeCall(L, 0, 0, "Lua timer");
    };
}

static const luaL_Reg kTimers[] = {
    // Timers.After(seconds, function [, ownerBrick])  - owner defaults to the script's brick
    {"After", [](lua_State* L) {
        Brick* owner = lua_isnoneornil(L, 3) ? CurrentBrick(L) : CheckBrick(L, 3);
        lua_pushinteger(L, Timers::After(CheckFloat(L, 1), MakeCallback(L, 2, owner), owner)); return 1; }},
    {"Every", [](lua_State* L) {
        Brick* owner = lua_isnoneornil(L, 3) ? CurrentBrick(L) : CheckBrick(L, 3);
        lua_pushinteger(L, Timers::Every(CheckFloat(L, 1), MakeCallback(L, 2, owner), owner)); return 1; }},
    {"Cancel",    [](lua_State* L) { Timers::Cancel((int)luaL_checkinteger(L, 1)); return 0; }},
    {"CancelAll", [](lua_State* L) { Timers::CancelAll(lua_isnoneornil(L, 1) ? CurrentBrick(L) : CheckBrick(L, 1)); return 0; }},
    {"Count",     [](lua_State* L) { lua_pushinteger(L, Timers::Count()); return 1; }},
    {nullptr, nullptr}
};

// Characters: the Character Controller (a capsule that walks into walls instead of through them)
static CharacterController* CheckCharacter(lua_State* L, int i)
{
    Brick* b = CheckBrick(L, i);
    CharacterController* cc = b ? b->GetComponent<CharacterController>() : nullptr;
    if (!cc) luaL_error(L, "%s has no Character Controller", b ? b->name.c_str() : "nil");
    return cc;
}
static const luaL_Reg kCharacters[] = {
    // Characters.Move(brick, motion) -> touched (a table: sides, above, below = true/false)
    {"Move", [](lua_State* L) {
        int f = CheckCharacter(L, 1)->Move(CheckVec3(L, 2));
        lua_createtable(L, 0, 3);
        lua_pushboolean(L, (f & CharacterController::Sides) != 0); lua_setfield(L, -2, "sides");
        lua_pushboolean(L, (f & CharacterController::Above) != 0); lua_setfield(L, -2, "above");
        lua_pushboolean(L, (f & CharacterController::Below) != 0); lua_setfield(L, -2, "below");
        return 1; }},
    {"IsGrounded", [](lua_State* L) { lua_pushboolean(L, CheckCharacter(L, 1)->IsGrounded()); return 1; }},
    {"Jump",       [](lua_State* L) { CheckCharacter(L, 1)->Jump(CheckFloat(L, 2)); return 0; }},
    {"Teleport",   [](lua_State* L) { CheckCharacter(L, 1)->Teleport(CheckVec3(L, 2)); return 0; }},
    {nullptr, nullptr}
};

// Quality: the game's graphics settings (Settings.json in its save folder; made by the launcher from the
// player's hardware, or from Project Settings > Quality). Changes show right away; Save() keeps them.
static const luaL_Reg kQuality[] = {
    {"Points",       [](lua_State* L) { lua_pushinteger(L, Quality::Points()); return 1; }},
    {"SetPoints",    [](lua_State* L) { Quality::SetPoints((int)CheckFloat(L, 1)); Quality::ApplyNow(); return 0; }},
    // Quality.Get("Bloom") -> true / false;  Quality.Get("Render Scale") -> 0.8   (nil: no such setting)
    {"Get",          [](lua_State* L) {
        double v = 0.0;
        std::string name = CheckString(L, 1);
        if (!Quality::GetValue(name, v)) { lua_pushnil(L); return 1; }
        static const char* numbers[] = { "Points", "Render Scale", "Shadow Resolution", "Shadow Distance", "FPS Limit" };
        bool number = false;
        for (const char* n : numbers) number = number || name == n;
        if (number) lua_pushnumber(L, v); else lua_pushboolean(L, v != 0.0);
        return 1; }},
    {"Set",          [](lua_State* L) {
        double v = lua_isboolean(L, 2) ? (lua_toboolean(L, 2) ? 1.0 : 0.0) : (double)CheckFloat(L, 2);
        bool ok = Quality::Set(CheckString(L, 1), v);
        if (ok) Quality::ApplyNow();
        lua_pushboolean(L, ok);
        return 1; }},
    {"Names",        [](lua_State* L) {
        std::vector<std::string> n = Quality::Names();
        lua_createtable(L, (int)n.size(), 0);
        for (size_t i = 0; i < n.size(); ++i) { lua_pushstring(L, n[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); }
        return 1; }},
    {"Save",         [](lua_State* L) { lua_pushboolean(L, Quality::Save()); return 1; }},
    {"DetectPoints", [](lua_State* L) { lua_pushinteger(L, Quality::DetectPoints()); return 1; }},     // this PC's hardware points
    {"Hardware",     [](lua_State* L) { lua_pushstring(L, Quality::DetectSummary().c_str()); return 1; }},
    {nullptr, nullptr}
};

static const luaL_Reg kPhysics[] = {
    // Physics.Raycast(origin, direction [, maxDistance = 1000, hitTriggers = false, layers = Physics.World])
    //   -> nil, or a table { brick = ..., point = vec3, distance = number }
    //   layers: Physics.World (default), Physics.Shots (the world + hitboxes: for bullets), Physics.Everything,
    //           or Physics.Default / Physics.Character / Physics.Hitbox added together
    {"Raycast", [](lua_State* L) {
        RaycastHit hit;
        if (!Physics::Raycast(CheckVec3(L, 1), CheckVec3(L, 2), OptFloat(L, 3, 1000.0f), hit, OptBool(L, 4, false),
                             (int)OptFloat(L, 5, (float)Physics::World))) { lua_pushnil(L); return 1; }
        lua_createtable(L, 0, 4);
        PushBrick(L, hit.brick);              lua_setfield(L, -2, "brick");
        PushVec3(L, hit.point);               lua_setfield(L, -2, "point");
        lua_pushnumber(L, hit.distance);      lua_setfield(L, -2, "distance");
        PushVec3(L, hit.normal);              lua_setfield(L, -2, "normal");
        return 1; }},
    {"OverlapSphere", [](lua_State* L) { PushBricks(L, Physics::OverlapSphere(CheckVec3(L, 1), CheckFloat(L, 2), OptBool(L, 3, true), (int)OptFloat(L, 4, (float)Physics::World))); return 1; }},
    {nullptr, nullptr}
};

void OpenBricks(lua_State* L)
{
    AddFunctions(L, "Bricks", kBricks);
    SetNumber(L, "Bricks", "Cube", Bricks::Cube);
    SetNumber(L, "Bricks", "Sphere", Bricks::Sphere);
    SetNumber(L, "Bricks", "Plane", Bricks::Plane);
    SetNumber(L, "Bricks", "Cylinder", Bricks::Cylinder);
    AddFunctions(L, "Timers", kTimers);
    AddFunctions(L, "Physics", kPhysics);
    AddFunctions(L, "Characters", kCharacters);
    AddFunctions(L, "Quality", kQuality);
    SetNumber(L, "Physics", "Default", Physics::Default);
    SetNumber(L, "Physics", "Character", Physics::Character);
    SetNumber(L, "Physics", "Hitbox", Physics::Hitbox);
    SetNumber(L, "Physics", "World", Physics::World);
    SetNumber(L, "Physics", "Shots", Physics::Shots);
    SetNumber(L, "Physics", "Everything", Physics::Everything);
}

} // namespace LuaLibs
} // namespace BE
