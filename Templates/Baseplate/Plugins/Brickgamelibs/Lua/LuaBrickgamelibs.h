// =============================================================================
//  LuaBrickgamelibs.h  -  Brickgamelibs, recreated for Lua scripts.
//
//  The same tables and functions as the C++ Brickgamelibs, so a Lua script
//  reads like a C++ script:
//
//      C++:   Transforms::SetPosition(b, {0, 2, 0});
//      Lua:   Transforms.SetPosition(b, vec3(0, 2, 0))      -- or  b:SetPosition(vec3(0, 2, 0))
//
//  Tables: Transforms  BrickObjects  Comps  Materials  MeshRenderers  Cameras
//          Lights  Bodies  Colliders  Scenes  Skins  Bricks  Timers  Physics  UI
//          Popups  GameData
//          Mathf  Random  Input  Key  Log    +  vec2 / vec3 / vec4 / color
//
//  Differences from C++ (because it's Lua):
//    * indices start at 1 (Transforms.GetChild(b, 1) = first child, bones too)
//    * "out" parameters become extra return values:
//        local lo, hi = Colliders.GetWorldBounds(b)
//        local pos, vel = Mathf.SmoothDamp(pos, target, vel, 0.3, dt)
//    * a brick is a handle: if the brick gets destroyed the handle just
//      stops doing anything (b.valid becomes false) - it never crashes.
//    * list elements in Comps.GetField / SetField count from 1 too:
//        Comps.GetField(b, "SkinSkeleton", "Bones[1].Rotation")      (C++: Bones[0])
//
//  Any Inspector field of any component (built-in, C++ scripts, other Lua scripts):
//      Comps.SetField(b, "Light", "Type", "Spot")             -- dropdowns: name or number
//      local h = Comps.GetField(b, "Spinner", "Bob Height")   -- a C++ script's field
//      Comps.SetField(b, "Orbiter", "speed", 90)              -- another Lua script's prop
//      Comps.SetField(b, "Material", "u_Color", color.red)    -- shader values + textures
//      for _, n in ipairs(Comps.Fields(b, "ParticleSystem")) do print(n) end
//
//  Adding your own Lua functions: write them like the ones in these files
//  (LuaTransforms.cpp is a good template) and call LuaLibs::AddFunctions in
//  Open() at the bottom of LuaBrickgamelibs.cpp.
// =============================================================================
#pragma once
#include "Scripting/LuaApi.h"
#include "Core/Math.h"
#include <string>

namespace BE {
class Brick;
struct FieldValue;

namespace LuaLibs {
    // ---- Lua states (used by the Lua Script component) ----
    // sandbox = only the parts without side effects (math, vectors, Mathf, Random...):
    // used to read a script's  props  in the editor without running the game.
    lua_State* NewState(bool sandbox = false);
    void       CloseState(lua_State* L);
    bool       IsStateOpen(lua_State* L, uint32_t serial);
    uint32_t   StateSerial(lua_State* L);

    // The brick whose script is running right now (default owner of Timers)
    void   SetCurrentBrick(lua_State* L, Brick* b);
    Brick* CurrentBrick(lua_State* L);

    // Runs the function below its nargs arguments, with a traceback and an endless-loop
    // guard (5 s while playing, 1 s in the editor sandbox). On error it logs
    // "<what>: <message + traceback>" (or stores it in *errorOut instead) and returns false.
    bool   SafeCall(lua_State* L, int nargs, int nresults, const char* what, std::string* errorOut = nullptr);

    // ---- Helpers for writing bindings ----
    void  AddFunctions(lua_State* L, const char* table, const luaL_Reg* functions);   // creates/extends a global table
    void  SetNumber(lua_State* L, const char* table, const char* name, double value); // e.g. enum values

    void  PushVec2(lua_State* L, const vec2& v);
    void  PushVec3(lua_State* L, const vec3& v);
    void  PushVec4(lua_State* L, const vec4& v);
    bool  IsVec(lua_State* L, int idx, int components);    // a vec2 / vec3 / vec4 value
    vec2  CheckVec2(lua_State* L, int idx);
    vec3  CheckVec3(lua_State* L, int idx);
    vec4  CheckVec4(lua_State* L, int idx);                // also accepts a vec3 (w = 1)
    vec3  OptVec3(lua_State* L, int idx, const vec3& def);
    vec4  OptVec4(lua_State* L, int idx, const vec4& def);
    bool  OptBool(lua_State* L, int idx, bool def);
    float CheckFloat(lua_State* L, int idx);
    float OptFloat(lua_State* L, int idx, float def);
    std::string CheckString(lua_State* L, int idx);
    std::string OptString(lua_State* L, int idx, const char* def);

    void     PushBrick(lua_State* L, Brick* b);            // nil for null
    bool     IsBrick(lua_State* L, int idx);
    Brick*   CheckBrick(lua_State* L, int idx);            // error if not a brick; null if destroyed
    Brick*   OptBrick(lua_State* L, int idx);              // nil allowed
    uint64_t BrickId(lua_State* L, int idx);               // 0 for nil
    bool     IsBrickRefMarker(lua_State* L, int idx);      // the value BrickRef() returns (for props)

    // Lua value <-> FieldValue (Comps.GetField / SetField, C++ calling Lua scripts)
    void       PushFieldValue(lua_State* L, const FieldValue& v);
    FieldValue ToFieldValue(lua_State* L, int idx);        // tables / functions -> FieldValue::None

    // One file per area, like the C++ Brickgamelibs
    void OpenTypes(lua_State* L, bool sandbox);   // LuaTypes.cpp:      vec2/3/4, color, Brick handles, BrickRef, Log, print
    void OpenMath(lua_State* L);                  // LuaMath.cpp:       Mathf, Random
    void OpenInput(lua_State* L);                 // LuaInput.cpp:      Input, Key
    void OpenTransforms(lua_State* L);            // LuaTransforms.cpp: Transforms, BrickObjects
    void OpenComponents(lua_State* L);            // LuaComponents.cpp: Comps, Materials, MeshRenderers, Cameras,
                                                  //                    Lights, Bodies, Colliders, Scenes, Skins
    void OpenBricks(lua_State* L);                // LuaBricks.cpp:     Bricks, Timers, Physics
    void OpenUI(lua_State* L);                    // LuaUI.cpp:         UI (UI layers: text, buttons, sliders ...)
    void OpenWindows(lua_State* L);               // LuaWindows.cpp:    Popups (Window Popups), GameData (shared between scenes)
    void OpenGPU(lua_State* L);                   // LuaGPU.cpp:        GPU (which graphics API / card is in use)
}

} // namespace BE
