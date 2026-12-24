// =============================================================================
//  LuaUI.cpp (Brickgamelibs for Lua) - the UI table: UI layers from Lua scripts.
//
//  An element is its path ("HUD/TopBar/Score") or the number UI.Find returns:
//      local score = UI.Find("HUD/TopBar/Score")
//      UI.SetText(score, "Score: " .. points)
//      UI.OnClick("HUD/Pause", function() UI.ShowLayer("PauseMenu", true) end)
//      UI.OnValueChanged("Settings/Volume", function(v) print("volume", v) end)
//      UI.SetField(score, "Font Size", 40)          -- any Inspector field
// =============================================================================
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include "Brickgamelibs/UI.h"
#include "Brickgamelibs/Components.h"
#include <cstring>

namespace BE {
namespace LuaLibs {

// An element argument: a path string or an element id number
static UIElement* CheckElement(lua_State* L, int idx)
{
    UIDocument* d = UI::Document();
    if (!d) { luaL_error(L, "UI: only works in Play mode"); return nullptr; }
    UIElement* e = nullptr;
    if (lua_type(L, idx) == LUA_TNUMBER) {
        e = d->FindElement((uint64_t)lua_tointeger(L, idx));
        if (!e) luaL_error(L, "UI: element %d doesn't exist (any more)", (int)lua_tointeger(L, idx));
    } else {
        std::string path = CheckString(L, idx);
        e = d->Find(path);
        if (!e) luaL_error(L, "UI: no element '%s' (paths look like \"Layer/Element/Child\" - Copy Path in the UI Layers tab)", path.c_str());
    }
    return e;
}

static UIType TypeArg(lua_State* L, int idx)
{
    if (lua_type(L, idx) == LUA_TNUMBER) return (UIType)luaL_checkinteger(L, idx);
    std::string t = CheckString(L, idx);
    for (int i = 0; i <= (int)UIType::Slider; ++i) if (t == UITypeName((UIType)i)) return (UIType)i;
    luaL_error(L, "UI.Create: unknown type '%s' (Panel, Text, Image, Button, Toggle, Slider)", t.c_str());
    return UIType::Panel;
}

// A Lua function kept for a callback: it's called back as long as its Lua state is open
struct LuaCallback {
    lua_State* L; int ref; uint32_t serial; Brick* brick; std::string what;
};
static LuaCallback KeepFunction(lua_State* L, int idx, const char* what, UIElement* e)
{
    luaL_checktype(L, idx, LUA_TFUNCTION);
    lua_pushvalue(L, idx);
    return { L, luaL_ref(L, LUA_REGISTRYINDEX), StateSerial(L), CurrentBrick(L), std::string(what) + " of '" + e->name + "'" };
}
static void RunCallback(const LuaCallback& cb, bool withValue, float value)
{
    if (!IsStateOpen(cb.L, cb.serial)) return;
    lua_rawgeti(cb.L, LUA_REGISTRYINDEX, cb.ref);
    if (withValue) lua_pushnumber(cb.L, value);
    Brick* prev = CurrentBrick(cb.L);
    SetCurrentBrick(cb.L, cb.brick);
    SafeCall(cb.L, withValue ? 1 : 0, 0, cb.what.c_str());
    SetCurrentBrick(cb.L, prev);
}

static const luaL_Reg kUI[] = {
    {"Find", [](lua_State* L) {
        UIDocument* d = UI::Document();
        UIElement* e = d ? d->Find(CheckString(L, 1)) : nullptr;
        if (e) lua_pushinteger(L, (lua_Integer)e->id); else lua_pushnil(L);
        return 1; }},
    {"Exists",         [](lua_State* L) { UIDocument* d = UI::Document(); lua_pushboolean(L, d && d->Find(CheckString(L, 1))); return 1; }},
    {"PathOf",         [](lua_State* L) { lua_pushstring(L, UI::PathOf(CheckElement(L, 1)).c_str()); return 1; }},
    {"ShowLayer",      [](lua_State* L) { UI::ShowLayer(CheckString(L, 1), lua_isnoneornil(L, 2) ? true : lua_toboolean(L, 2) != 0); return 0; }},
    {"HideLayer",      [](lua_State* L) { UI::ShowLayer(CheckString(L, 1), false); return 0; }},
    {"IsLayerVisible", [](lua_State* L) { lua_pushboolean(L, UI::IsLayerVisible(CheckString(L, 1))); return 1; }},
    {"SetVisible",     [](lua_State* L) { UI::SetVisible(CheckElement(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"IsVisible",      [](lua_State* L) { lua_pushboolean(L, UI::IsVisible(CheckElement(L, 1))); return 1; }},
    {"SetText",        [](lua_State* L) { UIElement* e = CheckElement(L, 1); size_t n; const char* t = luaL_tolstring(L, 2, &n); UI::SetText(e, std::string(t, n)); return 0; }},
    {"GetText",        [](lua_State* L) { lua_pushstring(L, UI::GetText(CheckElement(L, 1)).c_str()); return 1; }},
    {"SetColor",       [](lua_State* L) { UI::SetColor(CheckElement(L, 1), CheckVec4(L, 2)); return 0; }},
    {"SetTextColor",   [](lua_State* L) { UI::SetTextColor(CheckElement(L, 1), CheckVec4(L, 2)); return 0; }},
    {"SetImage",       [](lua_State* L) { UI::SetImage(CheckElement(L, 1), CheckString(L, 2)); return 0; }},
    {"SetPosition",    [](lua_State* L) { UI::SetPosition(CheckElement(L, 1), CheckVec2(L, 2)); return 0; }},
    {"GetPosition",    [](lua_State* L) { PushVec2(L, UI::GetPosition(CheckElement(L, 1))); return 1; }},
    {"SetSize",        [](lua_State* L) { UI::SetSize(CheckElement(L, 1), CheckVec2(L, 2)); return 0; }},
    {"GetSize",        [](lua_State* L) { PushVec2(L, UI::GetSize(CheckElement(L, 1))); return 1; }},
    {"SetInteractable",[](lua_State* L) { UI::SetInteractable(CheckElement(L, 1), lua_toboolean(L, 2) != 0); return 0; }},
    {"GetValue",       [](lua_State* L) { lua_pushnumber(L, UI::GetValue(CheckElement(L, 1))); return 1; }},
    {"SetValue",       [](lua_State* L) { UI::SetValue(CheckElement(L, 1), CheckFloat(L, 2), OptBool(L, 3, false)); return 0; }},
    {"IsOn",           [](lua_State* L) { lua_pushboolean(L, UI::IsOn(CheckElement(L, 1))); return 1; }},
    {"SetOn",          [](lua_State* L) { UI::SetOn(CheckElement(L, 1), lua_toboolean(L, 2) != 0, OptBool(L, 3, false)); return 0; }},
    {"IsHovered",      [](lua_State* L) { lua_pushboolean(L, UI::IsHovered(CheckElement(L, 1))); return 1; }},
    {"IsPressed",      [](lua_State* L) { lua_pushboolean(L, UI::IsPressed(CheckElement(L, 1))); return 1; }},
    {"IsPointerOverUI",[](lua_State* L) { lua_pushboolean(L, UI::IsPointerOverUI()); return 1; }},
    {"OnClick", [](lua_State* L) {
        UIElement* e = CheckElement(L, 1);
        LuaCallback cb = KeepFunction(L, 2, "UI.OnClick callback", e);
        UI::AddClickCallback(e->id, [cb] { RunCallback(cb, false, 0.0f); });
        return 0; }},
    {"OnValueChanged", [](lua_State* L) {
        UIElement* e = CheckElement(L, 1);
        LuaCallback cb = KeepFunction(L, 2, "UI.OnValueChanged callback", e);
        UI::AddValueCallback(e->id, [cb](float v) { RunCallback(cb, true, v); });
        return 0; }},
    {"ClearCallbacks", [](lua_State* L) { UI::ClearCallbacks(CheckElement(L, 1)); return 0; }},
    {"Create", [](lua_State* L) {
        UIElement* e = UI::Create(CheckString(L, 1), TypeArg(L, 2), OptString(L, 3, ""));
        if (e) lua_pushinteger(L, (lua_Integer)e->id); else lua_pushnil(L);
        return 1; }},
    {"Destroy",        [](lua_State* L) { UI::Destroy(CheckElement(L, 1)); return 0; }},
    {"GetField", [](lua_State* L) {
        UIElement* e = CheckElement(L, 1);
        std::string err;
        FieldValue v = Comps::GetFieldOf([e](Reflector& r) { e->Reflect(r); }, "UI element '" + e->name + "'", CheckString(L, 2), &err, 1);
        if (!err.empty()) return luaL_error(L, "%s", err.c_str());
        PushFieldValue(L, v);
        if (v.type == FieldValue::Number && v.integer && !v.text.empty()) { lua_pushstring(L, v.text.c_str()); return 2; }
        return 1; }},
    {"SetField", [](lua_State* L) {
        UIElement* e = CheckElement(L, 1);
        if (lua_gettop(L) < 3) return luaL_error(L, "UI.SetField(element, field, value): the value is missing");
        std::string err;
        if (!Comps::SetFieldOf([e](Reflector& r) { e->Reflect(r); }, "UI element '" + e->name + "'", CheckString(L, 2), ToFieldValue(L, 3), &err, 1))
            return luaL_error(L, "%s", err.c_str());
        return 0; }},
    {"Fields", [](lua_State* L) {
        std::vector<std::string> names = UI::Fields(CheckElement(L, 1));
        lua_createtable(L, (int)names.size(), 0);
        for (size_t i = 0; i < names.size(); ++i) { lua_pushstring(L, names[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); }
        return 1; }},
    {nullptr, nullptr}
};

void OpenUI(lua_State* L)
{
    AddFunctions(L, "UI", kUI);
    SetNumber(L, "UI", "Panel", (double)UIType::Panel);
    SetNumber(L, "UI", "Text", (double)UIType::Text);
    SetNumber(L, "UI", "Image", (double)UIType::Image);
    SetNumber(L, "UI", "Button", (double)UIType::Button);
    SetNumber(L, "UI", "Toggle", (double)UIType::Toggle);
    SetNumber(L, "UI", "Slider", (double)UIType::Slider);
}

} // namespace LuaLibs
} // namespace BE
