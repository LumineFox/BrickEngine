// =============================================================================
//  LuaWindows.cpp (Brickgamelibs for Lua) - Popups and GameData tables.
//
//      Popups.Toggle(brick)                       -- the Window Popup on this brick
//      local preview = Popups.FindIn(brick, "Preview")
//      GameData.Set("volume", 0.8)
//      local v = GameData.Get("volume", 1.0)      -- with a fallback
//      Popups.CloseThisWindow()                   -- from a script inside the window's scene
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/Windows.h"

namespace BE {
namespace LuaLibs {

static const luaL_Reg kPopups[] = {
    {"Open",            [](lua_State* L) { Popups::Open(CheckBrick(L, 1)); return 0; }},
    {"Close",           [](lua_State* L) { Popups::Close(CheckBrick(L, 1)); return 0; }},
    {"Toggle",          [](lua_State* L) { Popups::Toggle(CheckBrick(L, 1)); return 0; }},
    {"IsOpen",          [](lua_State* L) { lua_pushboolean(L, Popups::IsOpen(CheckBrick(L, 1))); return 1; }},
    {"FindIn",          [](lua_State* L) { PushBrick(L, Popups::FindIn(CheckBrick(L, 1), CheckString(L, 2))); return 1; }},
    {"FindInMain",      [](lua_State* L) { PushBrick(L, Popups::FindInMain(CheckString(L, 1))); return 1; }},
    {"InPopup",         [](lua_State* L) { lua_pushboolean(L, Popups::InPopup()); return 1; }},
    {"CloseThisWindow", [](lua_State*)   { Popups::CloseThisWindow(); return 0; }},
    {nullptr, nullptr}
};

static const luaL_Reg kGameData[] = {
    {"Set", [](lua_State* L) {
        if (lua_gettop(L) < 2) return luaL_error(L, "GameData.Set(key, value): the value is missing");
        GameData::Set(CheckString(L, 1), ToFieldValue(L, 2));
        return 0; }},
    {"Get", [](lua_State* L) {
        FieldValue v = GameData::Get(CheckString(L, 1));
        if (v.IsNone()) { lua_settop(L, 2); lua_pushvalue(L, 2); }   // the fallback (or nil)
        else PushFieldValue(L, v);
        return 1; }},
    {"Has",    [](lua_State* L) { lua_pushboolean(L, GameData::Has(CheckString(L, 1))); return 1; }},
    {"Remove", [](lua_State* L) { GameData::Remove(CheckString(L, 1)); return 0; }},
    {"Clear",  [](lua_State*)   { GameData::Clear(); return 0; }},
    {"Keys", [](lua_State* L) {
        std::vector<std::string> keys = GameData::Keys();
        lua_createtable(L, (int)keys.size(), 0);
        for (size_t i = 0; i < keys.size(); ++i) { lua_pushstring(L, keys[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); }
        return 1; }},
    // file names from scripts follow the Lua file rules (project + save folder, see Project Settings > Scripting)
    {"SaveToFile",   [](lua_State* L) {
        std::string path = CheckString(L, 1), why;
        if (!LuaApi::CheckScriptPath(path, true, why)) return luaL_error(L, "%s", why.c_str());
        lua_pushboolean(L, GameData::SaveToFile(path)); return 1; }},
    {"LoadFromFile", [](lua_State* L) {
        std::string path = CheckString(L, 1), why;
        if (!LuaApi::CheckScriptPath(path, false, why)) return luaL_error(L, "%s", why.c_str());
        lua_pushboolean(L, GameData::LoadFromFile(path)); return 1; }},
    {"SaveFolder",   [](lua_State* L) { lua_pushstring(L, LuaApi::SaveFolder().c_str()); return 1; }},
    {nullptr, nullptr}
};

void OpenWindows(lua_State* L)
{
    AddFunctions(L, "Popups", kPopups);
    AddFunctions(L, "GameData", kGameData);
}

} // namespace LuaLibs
} // namespace BE
