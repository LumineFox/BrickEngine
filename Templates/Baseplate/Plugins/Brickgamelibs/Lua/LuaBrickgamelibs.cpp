// =============================================================================
//  LuaBrickgamelibs.cpp - creates Lua states with Brickgamelibs inside.
//  (The functions themselves are in the Lua*.cpp files next to this one.)
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include <unordered_map>
#include <chrono>

namespace BE {
namespace LuaLibs {

static std::unordered_map<lua_State*, uint32_t> s_states;   // open states -> serial number
static std::unordered_map<lua_State*, float>    s_timeLimit; // seconds a single call may run
static uint32_t s_nextSerial = 1;

// ---- Endless-loop guard: every 100k Lua instructions, check the clock ----
using Clock = std::chrono::steady_clock;
static Clock::time_point s_deadline;
static int s_callDepth = 0;

static void Watchdog(lua_State* L, lua_Debug*)
{
    if (s_callDepth > 0 && Clock::now() > s_deadline)
        luaL_error(L, "the script ran for more than %d seconds without finishing - an endless loop?", (int)s_timeLimit[L]);
}

void AddFunctions(lua_State* L, const char* table, const luaL_Reg* functions)
{
    if (lua_getglobal(L, table) != LUA_TTABLE) { lua_pop(L, 1); lua_newtable(L); }
    luaL_setfuncs(L, functions, 0);
    lua_setglobal(L, table);
}

void SetNumber(lua_State* L, const char* table, const char* name, double value)
{
    if (lua_getglobal(L, table) != LUA_TTABLE) { lua_pop(L, 1); lua_newtable(L); }
    if (value == (double)(lua_Integer)value) lua_pushinteger(L, (lua_Integer)value); else lua_pushnumber(L, value);
    lua_setfield(L, -2, name);
    lua_setglobal(L, table);
}

// b:Name(...) works for every function of these tables (they all take the brick first)
static void BuildBrickMethods(lua_State* L)
{
    lua_newtable(L);
    for (const char* table : { "Comps", "Bricks", "BrickObjects", "Transforms" }) {   // later ones win
        if (lua_getglobal(L, table) == LUA_TTABLE) {
            lua_pushnil(L);
            while (lua_next(L, -2)) {                 // key at -2, value at -1
                if (lua_isfunction(L, -1)) { lua_pushvalue(L, -2); lua_insert(L, -2); lua_rawset(L, -5); }
                else lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    // Bricks.Find / Spawn don't take a brick first: no method for them
    for (const char* skip : { "Find", "FindAllNamed", "FindFirst", "FindAll", "Spawn", "SpawnShape" }) { lua_pushnil(L); lua_setfield(L, -2, skip); }
    lua_setfield(L, LUA_REGISTRYINDEX, "BE.BrickMethods");
}

lua_State* NewState(bool sandbox)
{
    std::string error;
    if (!LuaApi::Load(&error)) {
        static bool told = false;
        if (!told) { told = true; Log::Error("%s", error.c_str()); }
        return nullptr;
    }
    lua_State* L = luaL_newstate();
    if (!L) return nullptr;
    if (sandbox) {
        const struct { const char* name; lua_CFunction open; } libs[] = {
            { "_G", luaopen_base }, { "math", luaopen_math }, { "string", luaopen_string },
            { "table", luaopen_table }, { "utf8", luaopen_utf8 } };
        for (auto& lib : libs) { luaL_requiref(L, lib.name, lib.open, 1); lua_pop(L, 1); }
    } else {
        luaL_openlibs(L);
    }
    OpenTypes(L, sandbox);
    OpenMath(L);
    OpenInput(L);
    if (!sandbox) {
        OpenTransforms(L);
        OpenComponents(L);
        OpenBricks(L);
        OpenUI(L);
        OpenWindows(L);
        OpenGPU(L);
        BuildBrickMethods(L);
    }
    s_states[L] = s_nextSerial++;
    s_timeLimit[L] = sandbox ? 1.0f : 5.0f;
    lua_sethook(L, Watchdog, LUA_MASKCOUNT, 100000);
    return L;
}

void CloseState(lua_State* L)
{
    if (!L) return;
    s_states.erase(L);
    s_timeLimit.erase(L);
    lua_close(L);
}

bool IsStateOpen(lua_State* L, uint32_t serial)
{
    auto it = s_states.find(L);
    return it != s_states.end() && it->second == serial;
}

uint32_t StateSerial(lua_State* L)
{
    auto it = s_states.find(L);
    return it == s_states.end() ? 0 : it->second;
}

void SetCurrentBrick(lua_State* L, Brick* b)
{
    lua_pushinteger(L, b ? (lua_Integer)b->id : 0);
    lua_setfield(L, LUA_REGISTRYINDEX, "BE.CurrentBrick");
}

Brick* CurrentBrick(lua_State* L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "BE.CurrentBrick");
    uint64_t id = (uint64_t)lua_tointeger(L, -1);
    lua_pop(L, 1);
    Scene* s = Scene::Active();
    return (s && id) ? s->Find(id) : nullptr;
}

static int Traceback(lua_State* L)
{
    const char* msg = lua_tostring(L, 1);
    if (!msg) msg = luaL_tolstring(L, 1, nullptr);
    luaL_traceback(L, L, msg, 1);
    return 1;
}

bool SafeCall(lua_State* L, int nargs, int nresults, const char* what, std::string* errorOut)
{
    int fnIndex = lua_gettop(L) - nargs;
    lua_pushcfunction(L, Traceback);
    lua_insert(L, fnIndex);
    if (s_callDepth++ == 0) {
        auto it = s_timeLimit.find(L);
        float limit = it != s_timeLimit.end() ? it->second : 5.0f;
        s_deadline = Clock::now() + std::chrono::milliseconds((int)(limit * 1000.0f));
    }
    int status = lua_pcall(L, nargs, nresults, fnIndex);
    --s_callDepth;
    if (status != LUA_OK) {
        const char* msg = lua_tostring(L, -1);
        if (errorOut) *errorOut = msg ? msg : "error";
        else Log::Error("%s: %s", what, msg ? msg : "error");
        lua_pop(L, 1);
    }
    lua_remove(L, fnIndex);
    return status == LUA_OK;
}

} // namespace LuaLibs
} // namespace BE
