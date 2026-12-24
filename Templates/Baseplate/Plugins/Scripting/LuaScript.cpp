// =============================================================================
//  LuaScript.cpp  -  see LuaScript.h.
//
//  While playing, all Lua Scripts share one Lua state (created on the first
//  script, closed when Play stops) but each script gets its own globals table,
//  so two scripts can both have an Update() without clashing.
// =============================================================================
#include "Scripting/LuaScript.h"
#include "Core/Files.h"
#include "Brickgamelibs/Lua/LuaBrickgamelibs.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace BE {
namespace fs = std::filesystem;

// ============================ the Play-mode Lua state ============================
static lua_State* g_play = nullptr;

static void ClosePlayState()
{
    if (g_play) { LuaLibs::CloseState(g_play); g_play = nullptr; }
}
// Plugins get unloaded for a hot reload: close the state while its functions still exist
static struct PlayStateGuard { ~PlayStateGuard() { ClosePlayState(); } } s_playStateGuard;

// Scripts.Get(brick, "Orbiter") -> that script's globals (call its functions, read its props)
static int Scripts_Get(lua_State* L)
{
    Brick* b = LuaLibs::CheckBrick(L, 1);
    std::string name = LuaLibs::CheckString(L, 2);
    if (b)
        for (auto& c : b->GetComponents())
            if (std::string(c->TypeName()) == "LuaScript") {
                auto* s = static_cast<LuaScript*>(c.get());
                if (s->ScriptName() == name && s->PushEnvironment(L)) return 1;
            }
    lua_pushnil(L);
    return 1;
}

static lua_State* PlayState()
{
    if (!g_play) {
        g_play = LuaLibs::NewState(false);
        if (g_play) {
            static const luaL_Reg scripts[] = { {"Get", Scripts_Get}, {nullptr, nullptr} };
            LuaLibs::AddFunctions(g_play, "Scripts", scripts);
            lua_newtable(g_play);
            lua_setglobal(g_play, "Shared");     // data every script can see
            // require "Scripts.Helpers"  ->  Assets/Scripts/Helpers.lua  (a shared module)
            const char* path = "package.path = 'Assets/?.lua;Assets/?/init.lua;' .. package.path";
            if (luaL_loadbufferx(g_play, path, strlen(path), "=setup", "t") == LUA_OK) LuaLibs::SafeCall(g_play, 0, 0, "Lua setup");
        }
    }
    return g_play;
}

// A fresh Lua state for every Play session (like a fresh start of the game)
class LuaScriptSystem : public SceneSystem {
public:
    const char* Name() const override { return "Lua Scripts"; }
    // One Lua state for the whole Play session: Window Popup scenes join it (their scripts share
    // globals like Shared with the main scene), so only the first / last scene resets it.
    void OnBeginPlay(Scene&) override { if (Scene::PlayingScenes().size() <= 1) ClosePlayState(); }
    void OnEndPlay(Scene&) override   { if (Scene::PlayingScenes().size() <= 1) ClosePlayState(); }
};
REGISTER_SYSTEM(LuaScriptSystem)

// ================================== helpers ======================================
static bool ReadFile(const std::string& path, std::string& out)
{
    std::string inText_;   // the game archive first (built games), then the disk
    bool inFound_ = Files::ReadAll(path, inText_);
    std::istringstream in(inText_);
    if (!inFound_) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Pushes a new globals table for one script: unknown names fall back to the shared globals (_G)
static void PushNewEnvironment(lua_State* L, Brick* brick)
{
    lua_newtable(L);
    lua_newtable(L);
    lua_pushglobaltable(L);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    LuaLibs::PushBrick(L, brick);
    lua_setfield(L, -2, "brick");
}

static const char* kCallbackNames[] = { "Awake", "Start", "Update", "FixedUpdate", "LateUpdate", "OnDestroy",
                                        "OnCollisionEnter", "OnCollisionExit", "OnTriggerEnter", "OnTriggerExit" };

std::string LuaScript::ScriptName() const { return fs::path(script).stem().string(); }

fs::file_time_type LuaScript::FileTime() const
{
    std::error_code ec;
    auto t = script.empty() ? fs::file_time_type::min() : fs::last_write_time(script, ec);
    return ec ? fs::file_time_type::min() : t;
}

bool LuaScript::Alive() const
{
    return m_L && m_env != LUA_NOREF && LuaLibs::IsStateOpen(m_L, m_serial);
}

bool LuaScript::PushEnvironment(lua_State* L)
{
    if (!Alive() || L != m_L) return false;
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    return true;
}

void LuaScript::Release()
{
    if (Alive()) {
        luaL_unref(m_L, LUA_REGISTRYINDEX, m_env);
        for (int& f : m_fn) if (f != LUA_NOREF) luaL_unref(m_L, LUA_REGISTRYINDEX, f);
    }
    m_env = LUA_NOREF;
    for (int& f : m_fn) f = LUA_NOREF;
    m_L = nullptr;
}

LuaScript::~LuaScript() { Release(); }

// ============================== props <-> Inspector ===============================
void LuaScript::ReadPropsFrom(lua_State* L, int propsIdx)
{
    propsIdx = lua_absindex(L, propsIdx);
    std::vector<Prop> found;
    lua_pushnil(L);
    while (lua_next(L, propsIdx)) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            Prop p;
            p.name = lua_tostring(L, -2);
            bool ok = true;
            switch (lua_type(L, -1)) {
                case LUA_TNUMBER:  p.type = Prop::Number; p.integer = lua_isinteger(L, -1) != 0; p.value.x = (float)lua_tonumber(L, -1); break;
                case LUA_TBOOLEAN: p.type = Prop::Bool;   p.value.x = lua_toboolean(L, -1) ? 1.0f : 0.0f; break;
                case LUA_TSTRING:  p.type = Prop::Text;   p.text = lua_tostring(L, -1); break;
                default:
                    if      (LuaLibs::IsVec(L, -1, 2)) { p.type = Prop::Vec2;  p.value = vec4(LuaLibs::CheckVec2(L, -1), 0, 0); }
                    else if (LuaLibs::IsVec(L, -1, 3)) { p.type = Prop::Vec3;  p.value = vec4(LuaLibs::CheckVec3(L, -1), 0); }
                    else if (LuaLibs::IsVec(L, -1, 4)) { p.type = Prop::Color; p.value = LuaLibs::CheckVec4(L, -1); }
                    else if (LuaLibs::IsBrickRefMarker(L, -1)) p.type = Prop::BrickSlot;
                    else if (LuaLibs::IsBrick(L, -1)) { p.type = Prop::BrickSlot; p.brick = LuaLibs::BrickId(L, -1); }
                    else ok = false;      // tables, functions... aren't Inspector fields
            }
            if (ok) found.push_back(p);
        }
        lua_pop(L, 1);
    }
    std::sort(found.begin(), found.end(), [](const Prop& a, const Prop& b) { return a.name < b.name; });
    // values already set in the Inspector (or loaded from the scene) win over the script's defaults
    for (Prop& p : found)
        for (const Prop& old : props)
            if (old.name == p.name && old.type == p.type) { p.value = old.value; p.text = old.text; p.brick = old.brick; break; }
    props = std::move(found);
}

void LuaScript::ApplyProps()
{
    if (!Alive()) return;
    lua_State* L = m_L;
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    if (lua_getfield(L, -1, "props") != LUA_TTABLE) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, "props");
    }
    for (const Prop& p : props) {
        PushProp(L, p);
        lua_setfield(L, -2, p.name.c_str());
    }
    lua_pop(L, 2);
}

void LuaScript::PushProp(lua_State* L, const Prop& p)
{
    switch (p.type) {
        case Prop::Number:
            if (p.integer && std::floor(p.value.x) == p.value.x) lua_pushinteger(L, (lua_Integer)p.value.x);
            else lua_pushnumber(L, p.value.x);
            break;
        case Prop::Bool:      lua_pushboolean(L, p.value.x != 0.0f); break;
        case Prop::Text:      lua_pushstring(L, p.text.c_str()); break;
        case Prop::Vec2:      LuaLibs::PushVec2(L, vec2(p.value)); break;
        case Prop::Vec3:      LuaLibs::PushVec3(L, vec3(p.value)); break;
        case Prop::Color:     LuaLibs::PushVec4(L, p.value); break;
        case Prop::BrickSlot: { Scene* s = GetScene(); LuaLibs::PushBrick(L, (s && p.brick) ? s->Find(p.brick) : nullptr); break; }
        default:              lua_pushnil(L);
    }
}

// ======================= reaching the script from C++ =========================
bool LuaScript::HasProp(const std::string& name) const
{
    for (const Prop& p : props) if (p.name == name) return true;
    return false;
}

bool LuaScript::HasFunction(const std::string& name)
{
    if (!Alive()) return false;
    lua_State* L = m_L;
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    bool is = lua_getfield(L, -1, name.c_str()) == LUA_TFUNCTION;
    lua_settop(L, top);
    return is;
}

bool LuaScript::GetProp(const std::string& name, FieldValue& out)
{
    if (Alive()) {                                   // the value the running script has now
        lua_State* L = m_L;
        int top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
        bool ok = false;
        if (lua_getfield(L, -1, "props") == LUA_TTABLE && lua_getfield(L, -1, name.c_str()) != LUA_TNIL) {
            out = LuaLibs::ToFieldValue(L, -1);
            ok = true;
        }
        lua_settop(L, top);
        if (ok) return true;
    }
    for (const Prop& p : props) {
        if (p.name != name) continue;
        switch (p.type) {
            case Prop::Number:    out = p.integer ? FieldValue((int)p.value.x) : FieldValue(p.value.x); break;
            case Prop::Bool:      out = FieldValue(p.value.x != 0.0f); break;
            case Prop::Text:      out = FieldValue(p.text); break;
            case Prop::Vec2:      out = FieldValue(vec2(p.value)); break;
            case Prop::Vec3:      out = FieldValue(vec3(p.value)); break;
            case Prop::Color:     out = FieldValue(p.value); break;
            case Prop::BrickSlot: { Scene* s = GetScene() ? GetScene() : Scene::Active(); out = FieldValue((s && p.brick) ? s->Find(p.brick) : nullptr); break; }
            default:              out = FieldValue();
        }
        return true;
    }
    return false;
}

bool LuaScript::SetProp(const std::string& name, const FieldValue& v, std::string* error)
{
    Prop* p = nullptr;
    for (Prop& q : props) if (q.name == name) p = &q;
    if (!p) { if (error) *error = ScriptName() + ".lua has no prop '" + name + "'"; return false; }
    auto bad = [&](const char* wants) {
        if (error) *error = ScriptName() + ".lua prop '" + name + "' needs " + wants + ", got " + v.TypeName();
        return false;
    };
    bool num = v.type == FieldValue::Number || v.type == FieldValue::Bool;
    switch (p->type) {
        case Prop::Number:    if (!num) return bad("a number"); p->value.x = (float)v.number; break;
        case Prop::Bool:      if (!num) return bad("true/false"); p->value.x = v.number != 0.0 ? 1.0f : 0.0f; break;
        case Prop::Text:      if (v.type != FieldValue::Text) return bad("text"); p->text = v.text; break;
        case Prop::Vec2:      if (v.type < FieldValue::Vec2 || v.type > FieldValue::Vec4) return bad("a vec2"); p->value = vec4(vec2(v.vec), 0, 0); break;
        case Prop::Vec3:      if (v.type != FieldValue::Vec3 && v.type != FieldValue::Vec4) return bad("a vec3"); p->value = vec4(vec3(v.vec), 0); break;
        case Prop::Color:     if (v.type != FieldValue::Vec3 && v.type != FieldValue::Vec4) return bad("a color");
                              p->value = v.type == FieldValue::Vec3 ? vec4(vec3(v.vec), 1.0f) : v.vec; break;
        case Prop::BrickSlot: if (v.type == FieldValue::BrickRef) p->brick = v.brick ? v.brick->id : 0;
                              else if (v.type == FieldValue::None) p->brick = 0;
                              else return bad("a brick");
                              break;
    }
    if (Alive()) {                                   // only this prop: the script's other props keep their values
        lua_State* L = m_L;
        int top = lua_gettop(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
        if (lua_getfield(L, -1, "props") == LUA_TTABLE) {
            PushProp(L, *p);
            lua_setfield(L, -2, p->name.c_str());
        }
        lua_settop(L, top);
    }
    return true;
}

bool LuaScript::GetVariable(const std::string& name, FieldValue& out)
{
    if (name.rfind("props.", 0) == 0) return GetProp(name.substr(6), out);
    if (!Alive()) return false;
    lua_State* L = m_L;
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    bool ok = lua_getfield(L, -1, name.c_str()) != LUA_TNIL;
    if (ok) out = LuaLibs::ToFieldValue(L, -1);
    lua_settop(L, top);
    return ok || GetProp(name, out);
}

bool LuaScript::SetVariable(const std::string& name, const FieldValue& v, std::string* error)
{
    if (name.rfind("props.", 0) == 0) return SetProp(name.substr(6), v, error);
    if (!Alive()) { if (error) *error = ScriptName() + ".lua isn't running"; return false; }
    lua_State* L = m_L;
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    bool isGlobal = lua_getfield(L, -1, name.c_str()) != LUA_TNIL;
    lua_pop(L, 1);
    if (!isGlobal && HasProp(name)) { lua_settop(L, top); return SetProp(name, v, error); }   // "speed" = the prop
    LuaLibs::PushFieldValue(L, v);
    lua_setfield(L, -2, name.c_str());
    lua_settop(L, top);
    return true;
}

bool LuaScript::CallFunction(const std::string& name, const std::vector<FieldValue>& args, FieldValue* result)
{
    if (!IsRunning()) return false;
    lua_State* L = m_L;
    int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    if (lua_getfield(L, -1, name.c_str()) != LUA_TFUNCTION) {
        Log::Warn("Scripts::Call: %s.lua has no function '%s'", ScriptName().c_str(), name.c_str());
        lua_settop(L, top);
        return false;
    }
    for (const FieldValue& a : args) LuaLibs::PushFieldValue(L, a);
    Brick* prev = LuaLibs::CurrentBrick(L);          // C++ may call in while another script is running
    LuaLibs::SetCurrentBrick(L, GetBrick());
    Brick* b = GetBrick();
    std::string what = ScriptName() + ".lua " + name + "() on '" + (b ? b->name : std::string("?")) + "' (called from C++)";
    bool ok = LuaLibs::SafeCall(L, (int)args.size(), 1, what.c_str());
    if (ok && result) *result = LuaLibs::ToFieldValue(L, -1);
    LuaLibs::SetCurrentBrick(L, prev);
    lua_settop(L, top);
    return ok;
}

// Editor: run the file in a throw-away sandbox (no game functions) just to see its props
void LuaScript::ParseInEditor()
{
    m_parsedPath = script;
    m_parsedTime = FileTime();
    m_parseError.clear();
    if (script.empty()) return;
    std::string code;
    if (!ReadFile(script, code)) { m_parseError = "can't open " + script; return; }
    lua_State* S = LuaLibs::NewState(true);
    if (!S) { m_parseError = "Lua 5.4 isn't installed (see Logs)"; return; }
    PushNewEnvironment(S, nullptr);
    int env = lua_gettop(S);
    if (luaL_loadbufferx(S, code.data(), code.size(), ("@" + script).c_str(), "t") != LUA_OK) {
        m_parseError = lua_tostring(S, -1);
    } else {
        lua_pushvalue(S, env);
        lua_setupvalue(S, -2, 1);                          // the chunk's _ENV = this script's globals
        std::string err;
        if (!LuaLibs::SafeCall(S, 0, 0, "", &err))
            m_parseError = err.substr(0, err.find("\nstack traceback")) +
                           "\n(Only plain values work outside Play mode: keep game calls inside functions like Start.)";
        else if (lua_getfield(S, env, "props") == LUA_TTABLE) ReadPropsFrom(S, -1);
        else props.clear();
    }
    LuaLibs::CloseState(S);
}

// ============================ loading in Play mode ================================
bool LuaScript::Load(bool isReload)
{
    lua_State* L = PlayState();
    if (!L) { m_paused = true; return false; }
    Brick* b = GetBrick();
    std::string where = ScriptName() + ".lua on '" + (b ? b->name : std::string("?")) + "'";
    m_loadedTime = FileTime();
    m_loadedPath = script;

    if (script.empty()) { Log::Warn("Lua Script on '%s' has no script file", b ? b->name.c_str() : "?"); m_paused = true; return false; }
    std::string code;
    if (!ReadFile(script, code)) { Log::Error("Lua Script on '%s': can't open %s", b ? b->name.c_str() : "?", script.c_str()); m_paused = true; return false; }

    if (!isReload || !Alive()) {
        Release();
        m_L = L;
        m_serial = LuaLibs::StateSerial(L);
        PushNewEnvironment(L, b);
        m_env = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    if (luaL_loadbufferx(L, code.data(), code.size(), ("@" + script).c_str(), "t") != LUA_OK) {
        Log::Error("Lua Script %s: %s", where.c_str(), lua_tostring(L, -1));    // syntax error, with the line
        lua_pop(L, 1);
        m_paused = true;
        return false;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    lua_setupvalue(L, -2, 1);
    LuaLibs::SetCurrentBrick(L, b);
    if (!LuaLibs::SafeCall(L, 0, 0, ("Lua Script " + where).c_str())) { m_paused = true; return false; }

    // Inspector values -> props
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
    if (lua_getfield(L, -1, "props") == LUA_TTABLE) ReadPropsFrom(L, -1);
    lua_pop(L, 2);
    ApplyProps();

    // Find the callbacks once (faster than looking them up every frame)
    for (int i = 0; i < CbCount; ++i) {
        if (m_fn[i] != LUA_NOREF) { luaL_unref(L, LUA_REGISTRYINDEX, m_fn[i]); m_fn[i] = LUA_NOREF; }
        lua_rawgeti(L, LUA_REGISTRYINDEX, m_env);
        if (lua_getfield(L, -1, kCallbackNames[i]) == LUA_TFUNCTION) m_fn[i] = luaL_ref(L, LUA_REGISTRYINDEX);
        else lua_pop(L, 1);
        lua_pop(L, 1);
    }
    m_paused = false;
    if (isReload) Log::Info("Reloaded %s", where.c_str());
    return true;
}

void LuaScript::Call(Callback cb, float dt, Brick* other)
{
    if (m_paused || !Alive() || m_fn[cb] == LUA_NOREF) return;
    lua_State* L = m_L;
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_fn[cb]);
    int nargs = 0;
    if (cb == CbUpdate || cb == CbFixedUpdate || cb == CbLateUpdate) { lua_pushnumber(L, dt); nargs = 1; }
    if (cb >= CbCollisionEnter) { LuaLibs::PushBrick(L, other); nargs = 1; }
    LuaLibs::SetCurrentBrick(L, GetBrick());
    Brick* b = GetBrick();
    std::string what = ScriptName() + ".lua " + kCallbackNames[cb] + "() on '" + (b ? b->name : std::string("?")) + "'";
    if (!LuaLibs::SafeCall(L, nargs, 0, what.c_str())) {
        m_paused = true;
        Log::Warn("%s.lua is paused after that error - fix it and save, it reloads by itself", ScriptName().c_str());
    }
}

// ================================== lifecycle =====================================
void LuaScript::Awake()
{
    if (Load(false)) Call(CbAwake);
}

void LuaScript::Start()
{
    if (m_paused || !Alive()) { m_needStart = true; return; }
    Call(CbStart);
}

void LuaScript::Update(float dt)
{
    // Saved the file? Reload it (also un-pauses a script that had an error)
    m_checkTimer += dt;
    if (m_checkTimer >= 0.5f) {
        m_checkTimer = 0.0f;
        auto t = FileTime();
        if (t != fs::file_time_type::min() && t != m_loadedTime) {
            bool wasBroken = m_paused || !Alive();
            if (Load(true) && wasBroken) {
                if (m_needStart) { m_needStart = false; Call(CbAwake); Call(CbStart); }
            }
        }
    }
    Call(CbUpdate, dt);
}

void LuaScript::FixedUpdate(float dt)          { Call(CbFixedUpdate, dt); }
void LuaScript::LateUpdate(float dt)           { Call(CbLateUpdate, dt); }
void LuaScript::OnDestroy()                    { Call(CbOnDestroy); }
void LuaScript::OnCollisionEnter(Brick* other) { Call(CbCollisionEnter, 0, other); }
void LuaScript::OnCollisionExit(Brick* other)  { Call(CbCollisionExit, 0, other); }
void LuaScript::OnTriggerEnter(Brick* other)   { Call(CbTriggerEnter, 0, other); }
void LuaScript::OnTriggerExit(Brick* other)    { Call(CbTriggerExit, 0, other); }

void LuaScript::OnValidate()
{
    if (Alive()) {                                     // playing: push Inspector edits into the script
        if (script != m_loadedPath) Load(false);       // a different file was picked
        else ApplyProps();
    } else {
        ParseInEditor();
    }
}

// ================================== Inspector =====================================
void LuaScript::Reflect(Reflector& r)
{
    r.Asset("Script", script, ".lua");

    if (!r.IsLoading() && !r.IsSaving()) {             // drawing the Inspector
        if (!Alive() && (script != m_parsedPath || FileTime() != m_parsedTime)) ParseInEditor();
        if (script.empty()) r.Info("Pick a .lua file, or drag one from the Project panel onto this brick.");
        else if (!m_parseError.empty()) r.Info(("Couldn't read props: " + m_parseError).c_str());
        if (m_paused && Alive()) r.Info("Paused after an error (see Logs). Fix the script and save to continue.");
        if (!props.empty()) r.Header("Props");
        for (Prop& p : props) {
            const char* n = p.name.c_str();
            switch (p.type) {
                case Prop::Number:
                    if (p.integer) { int i = (int)p.value.x; r.Field(n, i); p.value.x = (float)i; }
                    else r.Field(n, p.value.x);
                    break;
                case Prop::Bool:      { bool v = p.value.x != 0.0f; r.Field(n, v); p.value.x = v ? 1.0f : 0.0f; break; }
                case Prop::Text:      r.Field(n, p.text); break;
                case Prop::Vec2:      { vec2 v(p.value); r.Field(n, v); p.value = vec4(v, 0, 0); break; }
                case Prop::Vec3:      { vec3 v(p.value); r.Field(n, v); p.value = vec4(v, 0); break; }
                case Prop::Color:     r.Field(n, p.value, AsColor()); break;
                case Prop::BrickSlot: r.BrickRef(n, p.brick); break;
            }
        }
        return;
    }

    // Saving / loading the scene: the props as a list
    size_t count = props.size();
    if (r.BeginList("Props", count)) {
        if (r.IsLoading()) props.resize(count);
        for (size_t i = 0; i < count; ++i) {
            Prop& p = props[i];
            if (!r.BeginElement(i, p.name.c_str())) continue;
            r.Field("Name", p.name);
            r.Field("Type", p.type);
            r.Field("Value", p.value);
            r.Field("Text", p.text);
            r.BrickRef("Brick", p.brick);
            r.Field("Whole Number", p.integer);
            r.EndElement();
        }
        r.EndList();
    }
}

REGISTER_COMPONENT(LuaScript, "Scripting/Lua Script")

} // namespace BE
