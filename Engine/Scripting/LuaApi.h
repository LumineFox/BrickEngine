// =============================================================================
//  LuaApi.h  -  The Lua 5.4 C API, loaded at runtime.
//
//  The engine doesn't need Lua to build. When a Lua Script first runs, the
//  editor looks for the Lua 5.4 runtime and loads it, like it loads OpenGL:
//    1. a copy compiled INTO the editor: put the Lua source in ThirdParty/lua/src
//       (from lua.org) and run make - the Makefile picks it up by itself.
//    2. the system's Lua 5.4: liblua5.4.so.0 / liblua.so.5.4 ... (Linux),
//       lua54.dll (Windows, next to BrickEditor.exe or on PATH).
//
//  After  #include "Scripting/LuaApi.h"  you write normal Lua C API code
//  (lua_pushnumber, luaL_checkstring, ...) - only the functions listed below
//  exist. Add a line to BE_LUA_FUNCTIONS + a #define to use another one.
// =============================================================================
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// ---- Lua 5.4 types (same layout as lua.h) ------------------------------------
struct lua_State;
struct lua_Debug;
typedef double             lua_Number;
typedef long long          lua_Integer;
typedef unsigned long long lua_Unsigned;
typedef intptr_t           lua_KContext;
typedef int  (*lua_CFunction)(lua_State* L);
typedef int  (*lua_KFunction)(lua_State* L, int status, lua_KContext ctx);
typedef void (*lua_Hook)(lua_State* L, lua_Debug* ar);
struct luaL_Reg { const char* name; lua_CFunction func; };

// ---- Constants ------------------------------------------------------------------
#define LUA_VERSION_NUM     504
#define LUA_MULTRET         (-1)
#define LUA_REGISTRYINDEX   (-1000000 - 1000)
#define lua_upvalueindex(i) (LUA_REGISTRYINDEX - (i))
#define LUA_RIDX_GLOBALS    2
#define LUA_OK 0
#define LUA_YIELD 1
#define LUA_ERRRUN 2
#define LUA_ERRSYNTAX 3
#define LUA_ERRMEM 4
#define LUA_ERRERR 5
#define LUA_TNONE (-1)
#define LUA_TNIL 0
#define LUA_TBOOLEAN 1
#define LUA_TLIGHTUSERDATA 2
#define LUA_TNUMBER 3
#define LUA_TSTRING 4
#define LUA_TTABLE 5
#define LUA_TFUNCTION 6
#define LUA_TUSERDATA 7
#define LUA_TTHREAD 8
#define LUA_OPEQ 0
#define LUA_OPLT 1
#define LUA_OPLE 2
#define LUA_GCCOLLECT 2
#define LUA_GCCOUNT 3
#define LUA_GCCOUNTB 4
#define LUA_MASKCOUNT (1 << 3)
#define LUA_NOREF (-2)
#define LUA_REFNIL (-1)

// ---- The functions the engine loads ------------------------------------------------
#define BE_LUA_FUNCTIONS(X) \
    X(lua_State*,   luaL_newstate,      (void)) \
    X(void,         luaL_openlibs,      (lua_State*)) \
    X(void,         luaL_requiref,      (lua_State*, const char*, lua_CFunction, int)) \
    X(int,          luaopen_base,       (lua_State*)) \
    X(int,          luaopen_math,       (lua_State*)) \
    X(int,          luaopen_string,     (lua_State*)) \
    X(int,          luaopen_table,      (lua_State*)) \
    X(int,          luaopen_utf8,       (lua_State*)) \
    X(void,         lua_close,          (lua_State*)) \
    X(lua_Number,   lua_version,        (lua_State*)) \
    X(int,          lua_absindex,       (lua_State*, int)) \
    X(int,          lua_gettop,         (lua_State*)) \
    X(void,         lua_settop,         (lua_State*, int)) \
    X(void,         lua_pushvalue,      (lua_State*, int)) \
    X(void,         lua_rotate,         (lua_State*, int, int)) \
    X(void,         lua_copy,           (lua_State*, int, int)) \
    X(int,          lua_checkstack,     (lua_State*, int)) \
    X(int,          lua_isnumber,       (lua_State*, int)) \
    X(int,          lua_isstring,       (lua_State*, int)) \
    X(int,          lua_isinteger,      (lua_State*, int)) \
    X(int,          lua_type,           (lua_State*, int)) \
    X(const char*,  lua_typename,       (lua_State*, int)) \
    X(lua_Number,   lua_tonumberx,      (lua_State*, int, int*)) \
    X(lua_Integer,  lua_tointegerx,     (lua_State*, int, int*)) \
    X(int,          lua_toboolean,      (lua_State*, int)) \
    X(const char*,  lua_tolstring,      (lua_State*, int, size_t*)) \
    X(lua_Unsigned, lua_rawlen,         (lua_State*, int)) \
    X(void*,        lua_touserdata,     (lua_State*, int)) \
    X(int,          lua_rawequal,       (lua_State*, int, int)) \
    X(int,          lua_compare,        (lua_State*, int, int, int)) \
    X(void,         lua_pushnil,        (lua_State*)) \
    X(void,         lua_pushnumber,     (lua_State*, lua_Number)) \
    X(void,         lua_pushinteger,    (lua_State*, lua_Integer)) \
    X(const char*,  lua_pushlstring,    (lua_State*, const char*, size_t)) \
    X(const char*,  lua_pushstring,     (lua_State*, const char*)) \
    X(const char*,  lua_pushfstring,    (lua_State*, const char*, ...)) \
    X(void,         lua_pushcclosure,   (lua_State*, lua_CFunction, int)) \
    X(void,         lua_pushboolean,    (lua_State*, int)) \
    X(void,         lua_pushlightuserdata, (lua_State*, void*)) \
    X(int,          lua_getglobal,      (lua_State*, const char*)) \
    X(int,          lua_gettable,       (lua_State*, int)) \
    X(int,          lua_getfield,       (lua_State*, int, const char*)) \
    X(int,          lua_geti,           (lua_State*, int, lua_Integer)) \
    X(int,          lua_rawget,         (lua_State*, int)) \
    X(int,          lua_rawgeti,        (lua_State*, int, lua_Integer)) \
    X(void,         lua_createtable,    (lua_State*, int, int)) \
    X(void*,        lua_newuserdatauv,  (lua_State*, size_t, int)) \
    X(int,          lua_getmetatable,   (lua_State*, int)) \
    X(void,         lua_setglobal,      (lua_State*, const char*)) \
    X(void,         lua_settable,       (lua_State*, int)) \
    X(void,         lua_setfield,       (lua_State*, int, const char*)) \
    X(void,         lua_seti,           (lua_State*, int, lua_Integer)) \
    X(void,         lua_rawset,         (lua_State*, int)) \
    X(void,         lua_rawseti,        (lua_State*, int, lua_Integer)) \
    X(int,          lua_setmetatable,   (lua_State*, int)) \
    X(void,         lua_callk,          (lua_State*, int, int, lua_KContext, lua_KFunction)) \
    X(int,          lua_pcallk,         (lua_State*, int, int, int, lua_KContext, lua_KFunction)) \
    X(int,          lua_error,          (lua_State*)) \
    X(int,          lua_next,           (lua_State*, int)) \
    X(int,          lua_gc,             (lua_State*, int, ...)) \
    X(const char*,  lua_setupvalue,     (lua_State*, int, int)) \
    X(void,         lua_sethook,        (lua_State*, lua_Hook, int, int)) \
    X(int,          luaL_loadbufferx,   (lua_State*, const char*, size_t, const char*, const char*)) \
    X(int,          luaL_error,         (lua_State*, const char*, ...)) \
    X(int,          luaL_argerror,      (lua_State*, int, const char*)) \
    X(int,          luaL_typeerror,     (lua_State*, int, const char*)) \
    X(const char*,  luaL_checklstring,  (lua_State*, int, size_t*)) \
    X(const char*,  luaL_optlstring,    (lua_State*, int, const char*, size_t*)) \
    X(lua_Number,   luaL_checknumber,   (lua_State*, int)) \
    X(lua_Number,   luaL_optnumber,     (lua_State*, int, lua_Number)) \
    X(lua_Integer,  luaL_checkinteger,  (lua_State*, int)) \
    X(lua_Integer,  luaL_optinteger,    (lua_State*, int, lua_Integer)) \
    X(void,         luaL_checktype,     (lua_State*, int, int)) \
    X(int,          luaL_newmetatable,  (lua_State*, const char*)) \
    X(void,         luaL_setmetatable,  (lua_State*, const char*)) \
    X(void*,        luaL_testudata,     (lua_State*, int, const char*)) \
    X(void*,        luaL_checkudata,    (lua_State*, int, const char*)) \
    X(int,          luaL_ref,           (lua_State*, int)) \
    X(void,         luaL_unref,         (lua_State*, int, int)) \
    X(void,         luaL_setfuncs,      (lua_State*, const luaL_Reg*, int)) \
    X(void,         luaL_traceback,     (lua_State*, lua_State*, const char*, int)) \
    X(const char*,  luaL_tolstring,     (lua_State*, int, size_t*))

namespace BE {

struct LuaFunctions {
#define BE_LUA_MEMBER(ret, name, args) ret (*name) args = nullptr;
    BE_LUA_FUNCTIONS(BE_LUA_MEMBER)
#undef BE_LUA_MEMBER
};

namespace LuaApi {
    // Finds and loads Lua 5.4 (once). False + a readable reason if it isn't installed.
    bool Load(std::string* error = nullptr);
    bool IsLoaded();
    const std::string& Source();        // "built into the editor" / "liblua5.4.so.0" ...
    LuaFunctions& Fns();

    // Script safety (see LuaApi.cpp): may a Lua script read / write this file? false + the reason if not.
    // C++ functions that Lua can call with a file name (GameData.SaveToFile ...) check with this too.
    bool CheckScriptPath(const std::string& path, bool write, std::string& why);
    std::string SaveFolder();           // <user config>/Saves/<project>: where Lua save files go
}

} // namespace BE

// ---- Make the normal Lua API names call through the loaded functions ----------------
#ifndef BE_LUA_NO_MACROS
#define BE_LUA_(name) (::BE::LuaApi::Fns().name)
#define luaL_newstate      BE_LUA_(luaL_newstate)
#define luaL_openlibs      BE_LUA_(luaL_openlibs)
#define luaL_requiref      BE_LUA_(luaL_requiref)
#define luaopen_base       BE_LUA_(luaopen_base)
#define luaopen_math       BE_LUA_(luaopen_math)
#define luaopen_string     BE_LUA_(luaopen_string)
#define luaopen_table      BE_LUA_(luaopen_table)
#define luaopen_utf8       BE_LUA_(luaopen_utf8)
#define lua_close          BE_LUA_(lua_close)
#define lua_version        BE_LUA_(lua_version)
#define lua_absindex       BE_LUA_(lua_absindex)
#define lua_gettop         BE_LUA_(lua_gettop)
#define lua_settop         BE_LUA_(lua_settop)
#define lua_pushvalue      BE_LUA_(lua_pushvalue)
#define lua_rotate         BE_LUA_(lua_rotate)
#define lua_copy           BE_LUA_(lua_copy)
#define lua_checkstack     BE_LUA_(lua_checkstack)
#define lua_isnumber       BE_LUA_(lua_isnumber)
#define lua_isstring       BE_LUA_(lua_isstring)
#define lua_isinteger      BE_LUA_(lua_isinteger)
#define lua_type           BE_LUA_(lua_type)
#define lua_typename       BE_LUA_(lua_typename)
#define lua_tonumberx      BE_LUA_(lua_tonumberx)
#define lua_tointegerx     BE_LUA_(lua_tointegerx)
#define lua_toboolean      BE_LUA_(lua_toboolean)
#define lua_tolstring      BE_LUA_(lua_tolstring)
#define lua_rawlen         BE_LUA_(lua_rawlen)
#define lua_touserdata     BE_LUA_(lua_touserdata)
#define lua_rawequal       BE_LUA_(lua_rawequal)
#define lua_compare        BE_LUA_(lua_compare)
#define lua_pushnil        BE_LUA_(lua_pushnil)
#define lua_pushnumber     BE_LUA_(lua_pushnumber)
#define lua_pushinteger    BE_LUA_(lua_pushinteger)
#define lua_pushlstring    BE_LUA_(lua_pushlstring)
#define lua_pushstring     BE_LUA_(lua_pushstring)
#define lua_pushfstring    BE_LUA_(lua_pushfstring)
#define lua_pushcclosure   BE_LUA_(lua_pushcclosure)
#define lua_pushboolean    BE_LUA_(lua_pushboolean)
#define lua_pushlightuserdata BE_LUA_(lua_pushlightuserdata)
#define lua_getglobal      BE_LUA_(lua_getglobal)
#define lua_gettable       BE_LUA_(lua_gettable)
#define lua_getfield       BE_LUA_(lua_getfield)
#define lua_geti           BE_LUA_(lua_geti)
#define lua_rawget         BE_LUA_(lua_rawget)
#define lua_rawgeti        BE_LUA_(lua_rawgeti)
#define lua_createtable    BE_LUA_(lua_createtable)
#define lua_newuserdatauv  BE_LUA_(lua_newuserdatauv)
#define lua_getmetatable   BE_LUA_(lua_getmetatable)
#define lua_setglobal      BE_LUA_(lua_setglobal)
#define lua_settable       BE_LUA_(lua_settable)
#define lua_setfield       BE_LUA_(lua_setfield)
#define lua_seti           BE_LUA_(lua_seti)
#define lua_rawset         BE_LUA_(lua_rawset)
#define lua_rawseti        BE_LUA_(lua_rawseti)
#define lua_setmetatable   BE_LUA_(lua_setmetatable)
#define lua_callk          BE_LUA_(lua_callk)
#define lua_pcallk         BE_LUA_(lua_pcallk)
#define lua_error          BE_LUA_(lua_error)
#define lua_next           BE_LUA_(lua_next)
#define lua_gc             BE_LUA_(lua_gc)
#define lua_setupvalue     BE_LUA_(lua_setupvalue)
#define lua_sethook        BE_LUA_(lua_sethook)
#define luaL_loadbufferx   BE_LUA_(luaL_loadbufferx)
#define luaL_error         BE_LUA_(luaL_error)
#define luaL_argerror      BE_LUA_(luaL_argerror)
#define luaL_typeerror     BE_LUA_(luaL_typeerror)
#define luaL_checklstring  BE_LUA_(luaL_checklstring)
#define luaL_optlstring    BE_LUA_(luaL_optlstring)
#define luaL_checknumber   BE_LUA_(luaL_checknumber)
#define luaL_optnumber     BE_LUA_(luaL_optnumber)
#define luaL_checkinteger  BE_LUA_(luaL_checkinteger)
#define luaL_optinteger    BE_LUA_(luaL_optinteger)
#define luaL_checktype     BE_LUA_(luaL_checktype)
#define luaL_newmetatable  BE_LUA_(luaL_newmetatable)
#define luaL_setmetatable  BE_LUA_(luaL_setmetatable)
#define luaL_testudata     BE_LUA_(luaL_testudata)
#define luaL_checkudata    BE_LUA_(luaL_checkudata)
#define luaL_ref           BE_LUA_(luaL_ref)
#define luaL_unref         BE_LUA_(luaL_unref)
#define luaL_setfuncs      BE_LUA_(luaL_setfuncs)
#define luaL_traceback     BE_LUA_(luaL_traceback)
#define luaL_tolstring     BE_LUA_(luaL_tolstring)

// The usual lua.h / lauxlib.h shortcuts
#define lua_pop(L, n)             lua_settop(L, -(n) - 1)
#define lua_newtable(L)           lua_createtable(L, 0, 0)
#define lua_pushcfunction(L, f)   lua_pushcclosure(L, (f), 0)
#define lua_register(L, n, f)     (lua_pushcfunction(L, (f)), lua_setglobal(L, (n)))
#define lua_isfunction(L, n)      (lua_type(L, (n)) == LUA_TFUNCTION)
#define lua_istable(L, n)         (lua_type(L, (n)) == LUA_TTABLE)
#define lua_isnil(L, n)           (lua_type(L, (n)) == LUA_TNIL)
#define lua_isnoneornil(L, n)     (lua_type(L, (n)) <= 0)
#define lua_isboolean(L, n)       (lua_type(L, (n)) == LUA_TBOOLEAN)
#define lua_isuserdata(L, n)      (lua_type(L, (n)) == LUA_TUSERDATA)
#define lua_tonumber(L, i)        lua_tonumberx(L, (i), nullptr)
#define lua_tointeger(L, i)       lua_tointegerx(L, (i), nullptr)
#define lua_tostring(L, i)        lua_tolstring(L, (i), nullptr)
#define lua_call(L, n, r)         lua_callk(L, (n), (r), 0, nullptr)
#define lua_pcall(L, n, r, f)     lua_pcallk(L, (n), (r), (f), 0, nullptr)
#define lua_insert(L, idx)        lua_rotate(L, (idx), 1)
#define lua_remove(L, idx)        (lua_rotate(L, (idx), -1), lua_pop(L, 1))
#define lua_replace(L, idx)       (lua_copy(L, -1, (idx)), lua_pop(L, 1))
#define lua_newuserdata(L, s)     lua_newuserdatauv(L, (s), 1)
#define lua_pushliteral(L, s)     lua_pushstring(L, "" s)
#define lua_pushglobaltable(L)    ((void)lua_rawgeti(L, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS))
#define luaL_checkstring(L, n)    luaL_checklstring(L, (n), nullptr)
#define luaL_optstring(L, n, d)   luaL_optlstring(L, (n), (d), nullptr)
#define luaL_getmetatable(L, n)   (lua_getfield(L, LUA_REGISTRYINDEX, (n)))
#define luaL_loadbuffer(L, s, sz, n) luaL_loadbufferx(L, s, sz, n, nullptr)
#define luaL_typename(L, i)       lua_typename(L, lua_type(L, (i)))
#define luaL_argcheck(L, cond, arg, msg) ((void)((cond) || luaL_argerror(L, (arg), (msg))))
#endif
