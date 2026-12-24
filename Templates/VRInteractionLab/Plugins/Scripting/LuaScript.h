// =============================================================================
//  LuaScript.h  (Plugin)  -  runs a .lua file on a brick, like a C++ script.
//
//      -- Assets/Scripts/Orbiter.lua
//      props = { speed = 45.0, target = BrickRef(), tint = color(1, 0.5, 0) }   -- Inspector fields
//
//      function Start()        ... end      -- also: Awake, FixedUpdate(dt), LateUpdate(dt), OnDestroy,
//      function Update(dt)     ... end      --       OnCollisionEnter(other), OnCollisionExit(other),
//                                           --       OnTriggerEnter(other), OnTriggerExit(other)
//
//  Inside the script:  brick = the brick it's on,  props = its Inspector values,
//  and every Brickgamelibs table (see Plugins/Brickgamelibs/Lua).
//  Each script has its own globals; share data through the  Shared  table, or
//  reach another script with  Scripts.Get(someBrick, "Orbiter").
//  From C++:  Scripts::Call(b, "Orbiter", "Jump", { 5.0f }),  Scripts::Get(b, "Orbiter", "score"),
//             Comps::SetField(b, "Orbiter", "speed", 90.0f)   (props; live while playing)
//
//  Save the .lua file and it reloads - even in Play mode. An error is shown in
//  Logs with the line number; the script pauses until you fix and save it.
//  Lua itself: the Lua 5.4 runtime (see Engine/Scripting/LuaApi.h).
// =============================================================================
#pragma once
#include "Engine.h"
#include "Scripting/LuaApi.h"
#include <filesystem>

namespace BE {

class LuaScript : public Component {
    BRICK_COMPONENT(LuaScript)
public:
    std::string script;    // e.g. "Assets/Scripts/Orbiter.lua"

    // One Inspector field per entry in the script's  props  table
    struct Prop {
        enum Type { Number = 0, Bool = 1, Text = 2, Vec2 = 3, Vec3 = 4, Color = 5, BrickSlot = 6 };
        std::string name;
        int         type = Number;
        vec4        value { 0.0f };     // numbers, bools (0/1), vectors, colors
        std::string text;               // Text
        uint64_t    brick = 0;          // BrickSlot
        bool        integer = false;    // the script wrote a whole number (5, not 5.0)
    };
    std::vector<Prop> props;

    LuaScript() { for (int& f : m_fn) f = LUA_NOREF; }
    ~LuaScript() override;
    void Reflect(Reflector& r) override;
    void OnValidate() override;

    void Awake() override;
    void Start() override;
    void Update(float dt) override;
    void FixedUpdate(float dt) override;
    void LateUpdate(float dt) override;
    void OnDestroy() override;
    void OnCollisionEnter(Brick* other) override;
    void OnCollisionExit(Brick* other) override;
    void OnTriggerEnter(Brick* other) override;
    void OnTriggerExit(Brick* other) override;

    std::string ScriptName() const;          // "Orbiter"
    bool PushEnvironment(lua_State* L);      // its globals table (for Scripts.Get)

    // ---- Reaching the script from C++ (see Scripts:: and Comps::GetField in Brickgamelibs) ----
    bool IsRunning() const { return Alive() && !m_paused; }
    bool HasProp(const std::string& name) const;
    bool HasFunction(const std::string& name);      // Play mode: the script defines this function
    // A prop: the live value while playing (what the script has now), else the Inspector value
    bool GetProp(const std::string& name, FieldValue& out);
    // Sets the Inspector value and, while playing, the script's props.<name> - only that one prop
    bool SetProp(const std::string& name, const FieldValue& value, std::string* error = nullptr);
    // Play mode: a global variable ("score"), or "props.speed". Get falls back to a prop of that name.
    bool GetVariable(const std::string& name, FieldValue& out);
    bool SetVariable(const std::string& name, const FieldValue& value, std::string* error = nullptr);
    // Play mode: calls one of the script's functions; *result = its first return value
    bool CallFunction(const std::string& name, const std::vector<FieldValue>& args, FieldValue* result = nullptr);

private:
    enum Callback { CbAwake, CbStart, CbUpdate, CbFixedUpdate, CbLateUpdate, CbOnDestroy,
                    CbCollisionEnter, CbCollisionExit, CbTriggerEnter, CbTriggerExit, CbCount };
    bool Load(bool isReload);                // (re)runs the file in the Play-mode Lua state
    void Release();
    bool Alive() const;
    void Call(Callback cb, float dt = 0.0f, Brick* other = nullptr);
    void ApplyProps();                       // Inspector values -> props table
    void PushProp(lua_State* L, const Prop& p);   // one Inspector value as a Lua value
    void ReadPropsFrom(lua_State* L, int propsIdx);   // props table -> Inspector fields (keeps edited values)
    void ParseInEditor();                    // reads props without playing (sandbox)
    std::filesystem::file_time_type FileTime() const;

    lua_State* m_L = nullptr;
    uint32_t   m_serial = 0;
    int        m_env = LUA_NOREF;
    int        m_fn[CbCount];
    bool       m_paused = false;             // stopped by an error until the file changes
    bool       m_needStart = false;          // Start() was skipped (error) - run it after a fix
    float      m_checkTimer = 0.0f;
    std::filesystem::file_time_type m_loadedTime = std::filesystem::file_time_type::min();
    std::string m_loadedPath;
    // editor (not playing)
    std::string m_parsedPath;
    std::filesystem::file_time_type m_parsedTime = std::filesystem::file_time_type::min();
    std::string m_parseError;
};

} // namespace BE
