#include "Brickgamelibs/Components.h"
#include "Brickgamelibs/Bricks.h"
#include "Rendering/MeshRenderer.h"
#include "Rendering/Material.h"
#include "Rendering/Camera.h"
#include "Rendering/Light.h"
#include "Physics/DynamicBone.h"
#include "Physics/Colliders.h"
#include "Skinning/Skinmesh.h"
#include "Rendering/SceneSettings.h"
#include "Skinning/SkinSkeleton.h"
#include "Media/Sound.h"
#include "Media/AnimatedTexture.h"
#include "Media/Media.h"
#include "Animation/Animator.h"
#include "Effects/ParticleSystem.h"
#include "Scene/ComponentRegistry.h"
#include "Scene/Scene.h"
#include "Scripting/LuaScript.h"
#include "Core/Log.h"
#include <set>
#include <tuple>
#include <utility>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <functional>

namespace BE {

// Finds component T on b, or warns once (per brick + function) and returns null.
template<class T>
static T* Need(const Brick* b, const char* component, const char* func)
{
    if (!b) return nullptr;
    if (T* c = b->GetComponent<T>()) return c;
    static std::set<std::pair<uint64_t, std::string>> warned;
    if (warned.insert({ b->id, func }).second)
        Log::Warn("%s(): brick '%s' has no %s", func, b->name.c_str(), component);
    return nullptr;
}

// ============================ Comps (generic) =================================
Component* Comps::Add(Brick* b, const std::string& type) { return b ? b->AddComponent(type) : nullptr; }

// "Light", "BoxCollider#2" (the second BoxCollider), or a Lua script's name ("Orbiter", "Orbiter#2")
Component* Comps::Get(const Brick* b, const std::string& nameIn)
{
    if (!b) return nullptr;
    std::string name = nameIn;
    int nth = 1;
    size_t hash = name.rfind('#');
    if (hash != std::string::npos && hash + 1 < name.size() &&
        std::all_of(name.begin() + hash + 1, name.end(), [](char ch) { return std::isdigit((unsigned char)ch) != 0; })) {
        nth = std::max(1, std::atoi(name.c_str() + hash + 1));
        name.resize(hash);
    }
    int seen = 0;
    for (auto& c : b->GetComponents()) if (name == c->TypeName() && ++seen == nth) return c.get();
    seen = 0;
    for (auto& c : b->GetComponents())
        if (auto* ls = dynamic_cast<LuaScript*>(c.get()))
            if (ls->ScriptName() == name && ++seen == nth) return ls;
    return nullptr;
}

bool Comps::Remove(Brick* b, const std::string& type)
{
    if (Component* c = Get(b, type)) { b->RemoveComponent(c); return true; }
    return false;
}

void Comps::SetEnabled(Brick* b, const std::string& type, bool on) { if (Component* c = Get(b, type)) c->enabled = on; }

std::vector<std::string> Comps::List(const Brick* b)
{
    std::vector<std::string> out;
    if (b) for (auto& c : b->GetComponents()) out.push_back(c->TypeName());
    return out;
}

int Comps::Count(const Brick* b, bool includeHidden)
{
    int n = 0;
    if (b) for (auto& c : b->GetComponents()) if (includeHidden || !c->IsHidden()) ++n;
    return n;
}

// ======================= Any field of any component, by name =========================
// A component lists its fields ONCE, in Reflect() (the same function the Inspector and the
// scene files use). FieldAccess is a Reflector that, instead of drawing or saving, looks for
// one field and reads or writes it. So every component - built-in, your C++ scripts, Lua
// scripts - can be reached without writing anything extra for it.
const char* FieldValue::TypeName() const
{
    switch (type) {
        case Bool: return "true/false"; case Number: return "number"; case Text: return "text";
        case Vec2: return "vec2"; case Vec3: return "vec3"; case Vec4: return "vec4 / color";
        case BrickRef: return "brick"; default: return "nothing";
    }
}

std::string FieldValue::AsText() const
{
    char buf[128];
    switch (type) {
        case Text:     return text;
        case Bool:     return number != 0.0 ? "true" : "false";
        case Number:   if (!text.empty()) return text;                 // dropdown: the option's name
                       std::snprintf(buf, sizeof(buf), integer ? "%.0f" : "%g", number); return buf;
        case Vec2:     std::snprintf(buf, sizeof(buf), "(%g, %g)", vec.x, vec.y); return buf;
        case Vec3:     std::snprintf(buf, sizeof(buf), "(%g, %g, %g)", vec.x, vec.y, vec.z); return buf;
        case Vec4:     std::snprintf(buf, sizeof(buf), "(%g, %g, %g, %g)", vec.x, vec.y, vec.z, vec.w); return buf;
        case BrickRef: return brick ? brick->name : std::string();
        default:       return std::string();
    }
}

namespace {

// "Intensity"   or   "Bones[3].Rotation" / "Bones[Arm].Rotation"   or just "Bones" (= its length)
struct FieldPath {
    std::string field;          // the field, or the list's name
    bool        hasIndex = false;
    int         index = -1;     // element number (0-based by now), or -1 when picked by label
    std::string label;          // element picked by its label (e.g. a bone's name)
    std::string sub;            // the field inside that element
};

std::string Trim(const std::string& s)
{
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool ParsePath(const std::string& s, int indexBase, FieldPath& p, std::string& error)
{
    size_t lb = s.find('[');
    if (lb == std::string::npos) { p.field = Trim(s); return true; }
    size_t rb = s.find(']', lb);
    if (rb == std::string::npos) { error = "'" + s + "': missing ']'"; return false; }
    p.field = Trim(s.substr(0, lb));
    p.hasIndex = true;
    std::string idx = Trim(s.substr(lb + 1, rb - lb - 1));
    bool numeric = !idx.empty() && std::all_of(idx.begin(), idx.end(), [](char ch) { return std::isdigit((unsigned char)ch) != 0; });
    if (numeric) {
        p.index = std::atoi(idx.c_str()) - indexBase;
        if (p.index < 0) { error = "'" + s + "': lists start at " + std::to_string(indexBase); return false; }
    } else {
        p.label = idx;
    }
    std::string rest = s.substr(rb + 1);
    if (rest.size() < 2 || rest[0] != '.') {
        error = "'" + s + "': say which field of the element, e.g. " + p.field + "[" + idx + "].Position";
        return false;
    }
    p.sub = Trim(rest.substr(1));
    return true;
}

// Dropdown option by name: exact, or the part before " (" ("Cutout" = "Cutout (alpha test)"), any case
int FindOption(const std::string& want, const std::vector<std::string>& options)
{
    auto lower = [](std::string s) { for (char& ch : s) ch = (char)std::tolower((unsigned char)ch); return s; };
    std::string w = lower(want);
    for (size_t i = 0; i < options.size(); ++i) if (lower(options[i]) == w) return (int)i;
    for (size_t i = 0; i < options.size(); ++i) {
        std::string o = lower(options[i]);
        size_t paren = o.find(" (");
        if (paren != std::string::npos && Trim(o.substr(0, paren)) == w) return (int)i;
    }
    return -1;
}

class FieldAccess : public Reflector {
public:
    enum Mode { Get, Set, ListNames };
    // savingPass: pretend to be saving, so components list EVERY field (the Inspector
    // only shows some, e.g. Spot Angle only for spot lights)
    FieldAccess(Mode mode, const FieldPath* path, FieldValue* value, bool savingPass)
        : m_mode(mode), m_path(path), m_value(value) { saving = savingPass; }

    bool found = false;
    bool listSeen = false;              // the list in "List[i].Field" exists
    std::string error;
    std::vector<std::string> names;

    void Field(const char* n, bool& v, const FieldOptions& o) override        { Visit(n, v, o.readOnly); }
    void Field(const char* n, int& v, const FieldOptions& o) override         { Visit(n, v, o.readOnly); }
    void Field(const char* n, float& v, const FieldOptions& o) override       { Visit(n, v, o.readOnly); }
    void Field(const char* n, std::string& v, const FieldOptions& o) override { Visit(n, v, o.readOnly); }
    void Field(const char* n, vec2& v, const FieldOptions& o) override        { Visit(n, v, o.readOnly); }
    void Field(const char* n, vec3& v, const FieldOptions& o) override        { Visit(n, v, o.readOnly); }
    void Field(const char* n, vec4& v, const FieldOptions& o) override        { Visit(n, v, o.readOnly); }
    void Asset(const char* n, std::string& path, const char*) override        { Visit(n, path, false); }

    void Enum(const char* n, int& v, std::initializer_list<const char*> options) override {
        std::vector<std::string> o(options.begin(), options.end());
        VisitEnum(n, v, o);
    }
    void EnumList(const char* n, int& v, const std::vector<std::string>& options) override { VisitEnum(n, v, options); }

    void BrickRef(const char* n, uint64_t& id) override {
        if (!Hit(n)) return;
        if (m_mode == Get) {
            Scene* s = Scene::Active();
            *m_value = FieldValue(s && id ? s->Find(id) : nullptr);
        } else if (m_value->type == FieldValue::BrickRef) { id = m_value->brick ? m_value->brick->id : 0; changed = true; }
        else if (m_value->type == FieldValue::None || (m_value->type == FieldValue::Number && m_value->number == 0.0)) { id = 0; changed = true; }
        else Mismatch(n, "a brick (or nil / nullptr for none)");
    }

    // Shader values ("u_Color", "u_Smoothness") - each one is a field of its own
    void Properties(const char*, std::map<std::string, vec4>& values, const std::vector<ShaderProperty>& props) override {
        std::vector<std::pair<std::string, int>> all;     // name, ShaderProperty::Type (-1 = only in the values)
        for (const ShaderProperty& p : props) if (p.type != ShaderProperty::Texture) all.push_back({ p.name, (int)p.type });
        for (auto& kv : values)
            if (std::none_of(all.begin(), all.end(), [&](auto& a) { return a.first == kv.first; })) all.push_back({ kv.first, -1 });
        for (auto& [name, type] : all) {
            if (!Hit(name.c_str())) continue;
            vec4 def(0.0f);
            for (const ShaderProperty& p : props) if (p.name == name) def = p.defaultValue;
            auto it = values.find(name);
            vec4 cur = it != values.end() ? it->second : def;
            if (m_mode == Get) {
                if (type == ShaderProperty::Float)      *m_value = FieldValue(cur.x);
                else if (type == ShaderProperty::Vec2)  *m_value = FieldValue(vec2(cur));
                else if (type == ShaderProperty::Vec3)  *m_value = FieldValue(vec3(cur));
                else                                    *m_value = FieldValue(cur);
            } else {
                const FieldValue& v = *m_value;
                if (v.type == FieldValue::Number || v.type == FieldValue::Bool) values[name] = vec4((float)v.number, 0, 0, 0);
                else if (v.type == FieldValue::Vec2)    values[name] = vec4(vec2(v.vec), 0, 0);
                else if (v.type == FieldValue::Vec3)    values[name] = vec4(vec3(v.vec), type == ShaderProperty::Color ? 1.0f : 0.0f);
                else if (v.type == FieldValue::Vec4)    values[name] = v.vec;
                else { Mismatch(name.c_str(), "a number, vec2, vec3 or vec4 / color"); continue; }
                changed = true;
            }
        }
    }
    // Shader textures (sampler2D uniforms) - an image file or .stex per uniform
    void Textures(const char*, std::map<std::string, std::string>& textures, const std::vector<ShaderProperty>& props) override {
        std::vector<std::string> all;
        for (const ShaderProperty& p : props) if (p.type == ShaderProperty::Texture) all.push_back(p.name);
        for (auto& kv : textures) if (std::find(all.begin(), all.end(), kv.first) == all.end()) all.push_back(kv.first);
        for (const std::string& name : all) {
            if (!Hit(name.c_str())) continue;
            if (m_mode == Get) { auto it = textures.find(name); *m_value = FieldValue(it != textures.end() ? it->second : std::string()); }
            else if (m_value->type == FieldValue::Text) { textures[name] = m_value->text; changed = true; }
            else Mismatch(name.c_str(), "an image file path (text)");
        }
    }

    // Lists: "Bones" = its length, "Bones[3].Rotation" = a field of one element
    bool BeginList(const char* n, size_t& count) override {
        if (m_mode == ListNames) { if (m_depth == 0) names.push_back(n); return false; }
        if (found || m_depth != 0 || m_path->field != n) return false;
        if (!m_path->hasIndex) {
            found = true;
            if (m_mode == Get) *m_value = FieldValue((int)count);
            else error = std::string("'") + n + "' is a list - its length can't be changed from a script. "
                         "Set its elements: " + n + "[1].<field> (Lua) / " + n + "[0].<field> (C++)";
            return false;
        }
        listSeen = true;
        m_inTarget = true;
        ++m_depth;
        return true;
    }
    bool BeginElement(size_t i, const char* label) override {
        if (!m_inTarget || found) return false;
        bool match = m_path->index >= 0 ? (int)i == m_path->index : (label && m_path->label == label);
        if (match) m_inElement = true;
        return match;
    }
    void EndElement() override { m_inElement = false; }
    void EndList() override { if (m_inTarget) { m_inTarget = false; --m_depth; } }

private:
    bool Hit(const char* n) {
        if (m_mode == ListNames) {
            if (m_depth == 0 && std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
            return false;
        }
        if (found || !error.empty()) return false;
        bool match = m_path->hasIndex ? (m_inElement && m_path->sub == n) : (m_depth == 0 && m_path->field == n);
        if (match) found = true;
        return match;
    }
    void Mismatch(const char* n, const char* wants) {
        error = std::string("'") + n + "' needs " + wants + ", got " + m_value->TypeName();
    }

    static FieldValue ToValue(bool v)               { return FieldValue(v); }
    static FieldValue ToValue(int v)                { return FieldValue(v); }
    static FieldValue ToValue(float v)              { return FieldValue(v); }
    static FieldValue ToValue(const std::string& v) { return FieldValue(v); }
    static FieldValue ToValue(const vec2& v)        { return FieldValue(v); }
    static FieldValue ToValue(const vec3& v)        { return FieldValue(v); }
    static FieldValue ToValue(const vec4& v)        { return FieldValue(v); }

    bool IsNum() const { return m_value->type == FieldValue::Number || m_value->type == FieldValue::Bool; }
    bool Assign(const char* n, bool& v)        { if (!IsNum()) { Mismatch(n, "true/false"); return false; } v = m_value->number != 0.0; return true; }
    bool Assign(const char* n, int& v)         { if (!IsNum()) { Mismatch(n, "a whole number"); return false; } v = (int)std::lround(m_value->number); return true; }
    bool Assign(const char* n, float& v)       { if (!IsNum()) { Mismatch(n, "a number"); return false; } v = (float)m_value->number; return true; }
    bool Assign(const char* n, std::string& v) { if (m_value->type != FieldValue::Text) { Mismatch(n, "text"); return false; } v = m_value->text; return true; }
    bool Assign(const char* n, vec2& v) {
        if (m_value->type < FieldValue::Vec2 || m_value->type > FieldValue::Vec4) { Mismatch(n, "a vec2"); return false; }
        v = vec2(m_value->vec); return true;
    }
    bool Assign(const char* n, vec3& v) {
        if (m_value->type != FieldValue::Vec3 && m_value->type != FieldValue::Vec4) { Mismatch(n, "a vec3"); return false; }
        v = vec3(m_value->vec); return true;
    }
    bool Assign(const char* n, vec4& v) {
        if (m_value->type == FieldValue::Vec3) { v = vec4(vec3(m_value->vec), 1.0f); return true; }
        if (m_value->type != FieldValue::Vec4) { Mismatch(n, "a vec4 / color"); return false; }
        v = m_value->vec; return true;
    }

    template<class T> void Visit(const char* n, T& v, bool readOnly) {
        if (!Hit(n)) return;
        if (m_mode == Get) *m_value = ToValue(v);
        else if (readOnly) error = std::string("'") + n + "' is read-only";
        else if (Assign(n, v)) changed = true;
    }
    void VisitEnum(const char* n, int& v, const std::vector<std::string>& options) {
        if (!Hit(n)) return;
        if (m_mode == Get) {
            *m_value = FieldValue(v);
            if (v >= 0 && v < (int)options.size()) m_value->text = options[v];
            return;
        }
        int pick = -1;
        if (m_value->type == FieldValue::Text) {
            pick = FindOption(m_value->text, options);
            if (pick < 0) {
                error = std::string("'") + n + "' has no option '" + m_value->text + "'. Options:";
                for (const std::string& o : options) error += " '" + o + "'";
                return;
            }
        } else if (m_value->type == FieldValue::Number) {
            pick = (int)std::lround(m_value->number);
            if (!options.empty() && (pick < 0 || pick >= (int)options.size())) {
                error = std::string("'") + n + "': option " + std::to_string(pick) + " doesn't exist (0.." + std::to_string(options.size() - 1) + ")";
                return;
            }
        } else { Mismatch(n, "an option name (text) or number"); return; }
        v = pick;
        changed = true;
    }

    Mode              m_mode;
    const FieldPath*  m_path;
    FieldValue*       m_value;
    int               m_depth = 0;
    bool              m_inTarget = false, m_inElement = false;
};

// The built-in Transform isn't a component, but scripts can use it like one
bool TransformField(Brick* b, const FieldPath& p, FieldValue* get, const FieldValue* set, std::string& error)
{
    vec3* f = p.field == "Position" ? &b->transform.position : p.field == "Rotation" ? &b->transform.rotation :
              p.field == "Scale" ? &b->transform.scale : nullptr;
    if (!f || p.hasIndex) { error = "Transform has no field '" + p.field + "' (Position, Rotation, Scale)"; return false; }
    if (get) { *get = FieldValue(*f); return true; }
    if (set->type != FieldValue::Vec3 && set->type != FieldValue::Vec4) { error = "'" + p.field + "' needs a vec3, got " + std::string(set->TypeName()); return false; }
    *f = vec3(set->vec);
    return true;
}

void Report(const std::string& msg, std::string* error, const void* who)
{
    if (error) { *error = msg; return; }
    static std::set<std::pair<const void*, std::string>> warned;     // once per component + message
    if (warned.insert({ who, msg }).second) Log::Warn("%s", msg.c_str());
}

// Runs a Reflect() function: first like the Inspector, then (if not found) like saving -
// so fields the Inspector hides right now are reachable too.
bool RunAccessFn(const std::function<void(Reflector&)>& reflect, const std::string& what, FieldAccess::Mode mode,
                 const FieldPath& p, FieldValue* value, std::string& error, bool& changed)
{
    bool listSeen = false;
    changed = false;
    for (int pass = 0; pass < 2; ++pass) {
        FieldAccess a(mode, &p, value, pass == 1);
        reflect(a);
        if (!a.error.empty()) { error = a.error; return false; }
        if (a.found) { changed = a.changed; return true; }
        listSeen |= a.listSeen;
    }
    if (listSeen) error = what + ": '" + p.field + "' has no element [" +
                          (p.index >= 0 ? std::to_string(p.index) : p.label) + "] with a field '" + p.sub + "'";
    else          error = what + " has no field '" + p.field + "' (Fields() lists them)";
    return false;
}

bool RunAccess(Component* c, FieldAccess::Mode mode, const FieldPath& p, FieldValue* value, std::string& error)
{
    bool changed = false;
    if (!RunAccessFn([c](Reflector& r) { c->Reflect(r); }, c->TypeName(), mode, p, value, error, changed)) return false;
    if (mode == FieldAccess::Set && changed) c->OnValidate();
    return true;
}

} // namespace

FieldValue Comps::GetField(Component* c, const std::string& field, std::string* error, int base)
{
    FieldValue v;
    if (!c) { Report("GetField: no component", error, nullptr); return v; }
    std::string err;
    FieldPath p;
    if (!ParsePath(field, base, p, err)) { Report(err, error, c); return v; }
    if (auto* ls = dynamic_cast<LuaScript*>(c); ls && !p.hasIndex && ls->HasProp(p.field)) {   // live prop while playing
        ls->GetProp(p.field, v);
        return v;
    }
    if (!RunAccess(c, FieldAccess::Get, p, &v, err)) { Report(err, error, c); return FieldValue(); }
    return v;
}

bool Comps::SetField(Component* c, const std::string& field, const FieldValue& value, std::string* error, int base)
{
    if (!c) { Report("SetField: no component", error, nullptr); return false; }
    std::string err;
    FieldPath p;
    if (!ParsePath(field, base, p, err)) { Report(err, error, c); return false; }
    if (auto* ls = dynamic_cast<LuaScript*>(c); ls && !p.hasIndex && ls->HasProp(p.field)) {
        if (!ls->SetProp(p.field, value, &err)) { Report(err, error, c); return false; }
        return true;
    }
    // A material shared through a .mat file: this brick gets its own copy first (like Materials::)
    if (auto* m = dynamic_cast<Material*>(c); m && !m->materialFile.empty() && p.field != "Material File") m->MakeUnique();
    FieldValue v = value;
    if (!RunAccess(c, FieldAccess::Set, p, &v, err)) { Report(err, error, c); return false; }
    return true;
}

std::vector<std::string> Comps::Fields(Component* c)
{
    std::vector<std::string> out;
    if (!c) return out;
    if (auto* ls = dynamic_cast<LuaScript*>(c)) {         // a Lua script: its file + its props
        out.push_back("Script");
        for (const auto& pr : ls->props) out.push_back(pr.name);
        return out;
    }
    FieldPath none;
    for (int pass = 0; pass < 2; ++pass) {
        FieldAccess a(FieldAccess::ListNames, &none, nullptr, pass == 1);
        c->Reflect(a);
        for (auto& n : a.names) if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
    return out;
}

FieldValue Comps::GetField(const Brick* b, const std::string& component, const std::string& field, std::string* error, int base)
{
    if (!b) { Report("GetField: the brick is null (destroyed?)", error, nullptr); return FieldValue(); }
    if (component == "Transform") {
        std::string err; FieldPath p; FieldValue v;
        if (!ParsePath(field, base, p, err) || !TransformField(const_cast<Brick*>(b), p, &v, nullptr, err)) { Report(err, error, b); return FieldValue(); }
        return v;
    }
    Component* c = Get(b, component);
    if (!c) { Report("GetField: brick '" + b->name + "' has no " + component, error, b); return FieldValue(); }
    return GetField(c, field, error, base);
}

bool Comps::SetField(Brick* b, const std::string& component, const std::string& field, const FieldValue& value, std::string* error, int base)
{
    if (!b) { Report("SetField: the brick is null (destroyed?)", error, nullptr); return false; }
    if (component == "Transform") {
        std::string err; FieldPath p;
        if (!ParsePath(field, base, p, err) || !TransformField(b, p, nullptr, &value, err)) { Report(err, error, b); return false; }
        return true;
    }
    Component* c = Get(b, component);
    if (!c) { Report("SetField: brick '" + b->name + "' has no " + component, error, b); return false; }
    return SetField(c, field, value, error, base);
}

FieldValue Comps::GetFieldOf(const std::function<void(Reflector&)>& reflect, const std::string& what, const std::string& field,
                             std::string* error, int base)
{
    std::string err; FieldPath p; FieldValue v; bool changed = false;
    if (!ParsePath(field, base, p, err) || !RunAccessFn(reflect, what, FieldAccess::Get, p, &v, err, changed)) { Report(err, error, nullptr); return FieldValue(); }
    return v;
}

bool Comps::SetFieldOf(const std::function<void(Reflector&)>& reflect, const std::string& what, const std::string& field,
                       const FieldValue& value, std::string* error, int base)
{
    std::string err; FieldPath p; FieldValue v = value; bool changed = false;
    if (!ParsePath(field, base, p, err) || !RunAccessFn(reflect, what, FieldAccess::Set, p, &v, err, changed)) { Report(err, error, nullptr); return false; }
    return true;
}

std::vector<std::string> Comps::FieldsOf(const std::function<void(Reflector&)>& reflect)
{
    std::vector<std::string> out;
    FieldPath none;
    for (int pass = 0; pass < 2; ++pass) {
        FieldAccess a(FieldAccess::ListNames, &none, nullptr, pass == 1);
        reflect(a);
        for (auto& n : a.names) if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
    return out;
}

bool Comps::HasField(const Brick* b, const std::string& component, const std::string& field)
{
    std::string err;
    return !GetField(b, component, field, &err).IsNone();
}

std::vector<std::string> Comps::Fields(const Brick* b, const std::string& component)
{
    if (component == "Transform") return { "Position", "Rotation", "Scale" };
    return Fields(Get(b, component));
}

// ============================ Scripts (Lua, from C++) ==========================
LuaScript* Scripts::Find(const Brick* b, const std::string& name)
{
    return dynamic_cast<LuaScript*>(Comps::Get(b, name));
}

bool Scripts::IsRunning(const Brick* b, const std::string& name)
{
    LuaScript* s = Find(b, name);
    return s && s->IsRunning();
}

static LuaScript* NeedScript(const Brick* b, const std::string& name, const char* func)
{
    LuaScript* s = Scripts::Find(b, name);
    if (!s) Report(std::string("Scripts::") + func + ": brick '" + (b ? b->name : std::string("null")) + "' has no Lua script '" + name + "'", nullptr, b);
    else if (!s->IsRunning()) Report(std::string("Scripts::") + func + ": " + name + ".lua isn't running (only in Play mode, and not while it has an error)", nullptr, s);
    return (s && s->IsRunning()) ? s : nullptr;
}

FieldValue Scripts::Get(const Brick* b, const std::string& name, const std::string& variable)
{
    FieldValue v;
    if (LuaScript* s = NeedScript(b, name, "Get")) s->GetVariable(variable, v);
    return v;
}

bool Scripts::Set(Brick* b, const std::string& name, const std::string& variable, const FieldValue& value)
{
    LuaScript* s = NeedScript(b, name, "Set");
    if (!s) return false;
    std::string err;
    if (!s->SetVariable(variable, value, &err)) { Report(err, nullptr, s); return false; }
    return true;
}

FieldValue Scripts::Call(Brick* b, const std::string& name, const std::string& function, const std::vector<FieldValue>& args)
{
    FieldValue result;
    if (LuaScript* s = NeedScript(b, name, "Call")) s->CallFunction(function, args, &result);
    return result;
}

// ============================ BrickObjects =====================================
void        BrickObjects::SetActive(Brick* b, bool a)               { if (b) b->active = a; }
bool        BrickObjects::IsActive(const Brick* b)                  { return b && b->IsActiveInHierarchy(); }
void        BrickObjects::SetName(Brick* b, const std::string& n)   { if (b) b->name = n; }
std::string BrickObjects::GetName(const Brick* b)                   { return b ? b->name : std::string(); }
uint64_t    BrickObjects::GetId(const Brick* b)                     { return b ? b->id : 0; }
bool        BrickObjects::IsEmpty(const Brick* b)                   { return !b || b->IsEmpty(); }

// ============================ Material ==========================================
Material* Materials::Get(const Brick* b) { return b ? b->GetComponent<Material>() : nullptr; }
// Changing one brick's material: if it shares a .mat file it gets its own copy first (like Unity)
static Material* Own(Brick* b, const char* func) { auto* m = Need<Material>(b, "Material", func); if (m) m->MakeUnique(); return m; }
void Materials::SetFile(Brick* b, const std::string& matPath) { if (auto* m = Need<Material>(b, "Material", "Materials::SetFile")) m->materialFile = matPath; }
std::string Materials::GetFile(const Brick* b) { auto* m = Need<Material>(b, "Material", "Materials::GetFile"); return m ? m->materialFile : std::string(); }
void Materials::MakeUnique(Brick* b) { if (auto* m = Need<Material>(b, "Material", "Materials::MakeUnique")) m->MakeUnique(); }
void Materials::SetShader(Brick* b, const std::string& p)      { if (auto* m = Own(b, "Materials::SetShader")) m->shaderPath = p; }
void Materials::SetColor(Brick* b, const vec4& c, const std::string& u) { if (auto* m = Own(b, "Materials::SetColor")) m->values[u] = c; }
vec4 Materials::GetColor(const Brick* b, const std::string& u) { auto* m = Need<Material>(b, "Material", "Materials::GetColor"); return m ? m->Resolved()->GetValue(u, vec4(1.0f)) : vec4(1.0f); }
void Materials::SetFloat(Brick* b, const std::string& u, float v)  { if (auto* m = Own(b, "Materials::SetFloat")) m->SetFloat(u, v); }
float Materials::GetFloat(const Brick* b, const std::string& u)    { auto* m = Need<Material>(b, "Material", "Materials::GetFloat"); return m ? m->Resolved()->GetValue(u).x : 0.0f; }
void Materials::SetVector(Brick* b, const std::string& u, const vec4& v) { if (auto* m = Own(b, "Materials::SetVector")) m->values[u] = v; }
void Materials::SetTexture(Brick* b, const std::string& u, const std::string& p) { if (auto* m = Own(b, "Materials::SetTexture")) m->SetTexture(u, p); }
void Materials::SetBlendMode(Brick* b, Blend mode)              { if (auto* m = Own(b, "Materials::SetBlendMode")) m->blendMode = mode; }
void Materials::SetTransparencyLayer(Brick* b, int layer)      { if (auto* m = Own(b, "Materials::SetTransparencyLayer")) m->transparencyLayer = layer; }
void Materials::SetOpacity(Brick* b, float o)
{
    if (auto* m = Own(b, "Materials::SetOpacity")) {
        m->SetFloat("u_Opacity", o);
        if (o < 1.0f) m->blendMode = Material::Transparent;
    }
}

// ============================ Mesh Renderer =====================================
MeshRenderer* MeshRenderers::Get(const Brick* b) { return b ? b->GetComponent<MeshRenderer>() : nullptr; }
void MeshRenderers::SetShape(Brick* b, Shape s)
{
    if (auto* m = Need<MeshRenderer>(b, "Mesh Renderer", "MeshRenderers::SetShape")) m->shape = s;
}
void MeshRenderers::SetModel(Brick* b, const std::string& path)
{
    if (auto* m = Need<MeshRenderer>(b, "Mesh Renderer", "MeshRenderers::SetModel")) { m->shape = MeshRenderer::CustomModel; m->modelPath = path; }
}
void MeshRenderers::SetVisible(Brick* b, bool v)
{
    if (auto* m = Need<MeshRenderer>(b, "Mesh Renderer", "MeshRenderers::SetVisible")) m->enabled = v;
}
bool MeshRenderers::IsVisible(const Brick* b) { auto* m = Get(b); return m && m->enabled && b->IsActiveInHierarchy(); }
void MeshRenderers::SetCastShadows(Brick* b, bool c) { if (auto* m = Need<MeshRenderer>(b, "Mesh Renderer", "MeshRenderers::SetCastShadows")) m->castShadows = c; }

// ============================ Camera ============================================
Camera* Cameras::Get(const Brick* b) { return b ? b->GetComponent<Camera>() : nullptr; }

Camera* Cameras::Main()
{
    Camera* best = nullptr;
    for (Camera* c : Bricks::FindAll<Camera>())
        if (c->enabled && (!best || c->depth > best->depth)) best = c;
    return best;
}
Brick* Cameras::MainBrick() { Camera* c = Main(); return c ? c->GetBrick() : nullptr; }

void  Cameras::SetFieldOfView(Brick* b, float d) { if (auto* c = Need<Camera>(b, "Camera", "Cameras::SetFieldOfView")) c->fieldOfView = d; }
float Cameras::GetFieldOfView(const Brick* b)    { auto* c = Need<Camera>(b, "Camera", "Cameras::GetFieldOfView"); return c ? c->fieldOfView : 60.0f; }
void  Cameras::SetOrthographic(Brick* b, bool o, float size)
{
    if (auto* c = Need<Camera>(b, "Camera", "Cameras::SetOrthographic")) { c->orthographic = o; c->orthographicSize = size; }
}
void  Cameras::SetClipPlanes(Brick* b, float n, float f) { if (auto* c = Need<Camera>(b, "Camera", "Cameras::SetClipPlanes")) { c->nearClip = n; c->farClip = f; } }
void  Cameras::SetBackground(Brick* b, const vec4& col)  { if (auto* c = Need<Camera>(b, "Camera", "Cameras::SetBackground")) c->clearColor = col; }
void  Cameras::SetDepth(Brick* b, int d)                 { if (auto* c = Need<Camera>(b, "Camera", "Cameras::SetDepth")) c->depth = d; }

Ray Cameras::ScreenPointToRay(const Brick* b, const vec2& pixel, const vec2& screen)
{
    auto* c = Need<Camera>(b, "Camera", "Cameras::ScreenPointToRay");
    if (!c || screen.x <= 0 || screen.y <= 0) return Ray{ vec3(0.0f), vec3(0, 0, -1) };
    mat4 inv = glm::inverse(c->ProjectionMatrix(screen.x / screen.y) * c->ViewMatrix());
    float nx = pixel.x / screen.x * 2.0f - 1.0f, ny = 1.0f - pixel.y / screen.y * 2.0f;
    vec4 n = inv * vec4(nx, ny, -1, 1), f = inv * vec4(nx, ny, 1, 1);
    vec3 a = vec3(n) / n.w, bb = vec3(f) / f.w;
    return Ray{ a, glm::normalize(bb - a) };
}

vec3 Cameras::WorldToScreenPoint(const Brick* b, const vec3& world, const vec2& screen)
{
    auto* c = Need<Camera>(b, "Camera", "Cameras::WorldToScreenPoint");
    if (!c || screen.y <= 0) return vec3(0.0f);
    vec4 clip = c->ProjectionMatrix(screen.x / screen.y) * c->ViewMatrix() * vec4(world, 1.0f);
    if (std::abs(clip.w) < 1e-6f) return vec3(0.0f, 0.0f, -1.0f);
    vec3 ndc = vec3(clip) / clip.w;
    return vec3((ndc.x * 0.5f + 0.5f) * screen.x, (0.5f - ndc.y * 0.5f) * screen.y, clip.w);
}

// ============================ Light =============================================
Light* Lights::Get(const Brick* b) { return b ? b->GetComponent<Light>() : nullptr; }
void  Lights::SetType(Brick* b, Type t)          { if (auto* l = Need<Light>(b, "Light", "Lights::SetType")) l->type = t; }
void  Lights::SetColor(Brick* b, const vec3& c)  { if (auto* l = Need<Light>(b, "Light", "Lights::SetColor")) l->color = c; }
vec3  Lights::GetColor(const Brick* b)           { auto* l = Need<Light>(b, "Light", "Lights::GetColor"); return l ? l->color : vec3(1.0f); }
void  Lights::SetIntensity(Brick* b, float i)    { if (auto* l = Need<Light>(b, "Light", "Lights::SetIntensity")) l->intensity = i; }
float Lights::GetIntensity(const Brick* b)       { auto* l = Need<Light>(b, "Light", "Lights::GetIntensity"); return l ? l->intensity : 0.0f; }
void  Lights::SetRange(Brick* b, float r)        { if (auto* l = Need<Light>(b, "Light", "Lights::SetRange")) l->range = r; }
void  Lights::SetSpotAngle(Brick* b, float d)    { if (auto* l = Need<Light>(b, "Light", "Lights::SetSpotAngle")) l->spotAngle = d; }
float Lights::GetSpotAngle(const Brick* b)       { auto* l = Need<Light>(b, "Light", "Lights::GetSpotAngle"); return l ? l->spotAngle : 0.0f; }
void  Lights::SetSpotSoftness(Brick* b, float s) { if (auto* l = Need<Light>(b, "Light", "Lights::SetSpotSoftness")) l->spotSoftness = s; }
void  Lights::SetShadows(Brick* b, bool c, float s) { if (auto* l = Need<Light>(b, "Light", "Lights::SetShadows")) { l->castShadows = c; l->shadowStrength = s; } }

// ============================ Dynamic Bone ======================================
DynamicBone* Bodies::Get(const Brick* b) { return b ? b->GetComponent<DynamicBone>() : nullptr; }
vec3  Bodies::GetVelocity(const Brick* b)          { auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::GetVelocity"); return d ? d->velocity : vec3(0.0f); }
void  Bodies::SetVelocity(Brick* b, const vec3& v) { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::SetVelocity")) d->velocity = v; }
void  Bodies::AddForce(Brick* b, const vec3& f)    { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::AddForce")) d->AddForce(f); }
void  Bodies::AddImpulse(Brick* b, const vec3& i)  { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::AddImpulse")) d->AddImpulse(i); }
void  Bodies::Stop(Brick* b)                       { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::Stop")) d->velocity = vec3(0.0f); }
void  Bodies::SetMass(Brick* b, float m)           { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::SetMass")) d->mass = std::max(0.0001f, m); }
float Bodies::GetMass(const Brick* b)              { auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::GetMass"); return d ? d->mass : 0.0f; }
void  Bodies::SetDrag(Brick* b, float v)           { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::SetDrag")) d->drag = v; }
void  Bodies::SetGravity(Brick* b, bool g)         { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::SetGravity")) d->useGravity = g; }
void  Bodies::SetKinematic(Brick* b, bool k)       { if (auto* d = Need<DynamicBone>(b, "Dynamic Bone", "Bodies::SetKinematic")) d->isKinematic = k; }
bool  Bodies::IsKinematic(const Brick* b)          { auto* d = Get(b); return d && d->isKinematic; }

// ============================ Colliders =========================================
Collider* Colliders::Get(const Brick* b) { return b ? b->GetComponent<Collider>() : nullptr; }
void Colliders::SetTrigger(Brick* b, bool t)       { if (auto* c = Need<Collider>(b, "collider", "Colliders::SetTrigger")) c->isTrigger = t; }
bool Colliders::IsTrigger(const Brick* b)          { auto* c = Get(b); return c && c->isTrigger; }
void Colliders::SetBounciness(Brick* b, float v)   { if (auto* c = Need<Collider>(b, "collider", "Colliders::SetBounciness")) c->bounciness = v; }
void Colliders::SetFriction(Brick* b, float v)     { if (auto* c = Need<Collider>(b, "collider", "Colliders::SetFriction")) c->friction = v; }
void Colliders::SetCenter(Brick* b, const vec3& v) { if (auto* c = Need<Collider>(b, "collider", "Colliders::SetCenter")) c->center = v; }
void Colliders::SetBoxSize(Brick* b, const vec3& s)   { if (auto* c = Need<BoxCollider>(b, "Box Collider", "Colliders::SetBoxSize")) c->size = s; }
void Colliders::SetSphereRadius(Brick* b, float r)    { if (auto* c = Need<SphereCollider>(b, "Sphere Collider", "Colliders::SetSphereRadius")) c->radius = r; }

void Colliders::GetWorldBounds(const Brick* b, vec3& mn, vec3& mx)
{
    mn = mx = b ? b->WorldPosition() : vec3(0.0f);
    if (auto* c = Need<Collider>(b, "collider", "Colliders::GetWorldBounds")) { WorldShape s = c->GetWorldShape(); mn = s.min; mx = s.max; }
}

bool Colliders::Overlaps(const Brick* a, const Brick* b)
{
    Collider* ca = Get(a); Collider* cb = Get(b);
    if (!ca || !cb) return false;
    WorldShape sa = ca->GetWorldShape(), sb = cb->GetWorldShape();
    if (sa.kind == WorldShape::Sphere && sb.kind == WorldShape::Sphere)
        return glm::length(sa.center - sb.center) <= sa.radius + sb.radius;
    if (sa.kind == WorldShape::Sphere) return glm::length(glm::clamp(sa.center, sb.min, sb.max) - sa.center) <= sa.radius;
    if (sb.kind == WorldShape::Sphere) return glm::length(glm::clamp(sb.center, sa.min, sa.max) - sb.center) <= sb.radius;
    return glm::all(glm::lessThanEqual(sa.min, sb.max)) && glm::all(glm::lessThanEqual(sb.min, sa.max));
}

// ============================ Scene Settings =====================================
SceneSettings* Scenes::Settings()
{
    SceneSettings* s = Bricks::FindFirst<SceneSettings>();
    if (!s) {
        static bool warned = false;
        if (!warned) { warned = true; Log::Warn("Scenes: this scene has no Scene Settings (Window > Scene Settings > Add)"); }
    }
    return s;
}
void Scenes::SetSkybox(bool sky)                             { if (auto* s = Settings()) s->skyMode = sky ? SceneSettings::Skybox : SceneSettings::SolidColor; }
void Scenes::SetSkyValue(const std::string& u, const vec4& v) { if (auto* s = Settings()) { s->skyValues[u] = v; s->OnValidate(); } }
void Scenes::SetBackground(const vec4& c)                    { if (auto* s = Settings()) s->backgroundColor = c; }
void Scenes::SetAmbient(const vec3& c, float k)              { if (auto* s = Settings()) { s->ambientMode = SceneSettings::Flat; s->ambientColor = c; s->ambientIntensity = k; } }
void Scenes::SetAmbientGradient(const vec3& sky, const vec3& horizon, const vec3& ground)
{
    if (auto* s = Settings()) { s->ambientMode = SceneSettings::Gradient; s->ambientSkyColor = sky; s->ambientColor = horizon; s->ambientGroundColor = ground; }
}
void Scenes::SetFog(bool on, const vec3& c, float d)
{
    if (auto* s = Settings()) { s->fogMode = on ? SceneSettings::FogExponential : SceneSettings::FogOff; s->fogColor = c; s->fogDensity = d; s->fogMatchesHorizon = false; }
}
void Scenes::SetLinearFog(float start, float end, const vec3& c)
{
    if (auto* s = Settings()) { s->fogMode = SceneSettings::FogLinear; s->fogStart = start; s->fogEnd = end; s->fogColor = c; s->fogMatchesHorizon = false; }
}
void Scenes::BakeEnvironment() { if (auto* s = Settings()) s->RequestBake(); }
PostProcessing* Scenes::Post()                   { auto* s = Settings(); return s ? &s->post : nullptr; }
void Scenes::SetPostProcessing(bool on)          { if (auto* p = Post()) p->enabled = on; }
void Scenes::SetBloom(bool on, float k)          { if (auto* p = Post()) { p->bloom = on; p->bloomIntensity = k; if (on) p->enabled = true; } }
void Scenes::SetVignette(bool on, float k)       { if (auto* p = Post()) { p->vignette = on; p->vignetteIntensity = k; if (on) p->enabled = true; } }
void Scenes::SetDepthOfField(bool on, float d)   { if (auto* p = Post()) { p->depthOfField = on; p->dofFocusDistance = d; if (on) p->enabled = true; } }
void Scenes::SetExposure(float ev)               { if (auto* p = Post()) { p->colorGrading = true; p->exposure = ev; p->enabled = true; } }
void Scenes::SetSaturation(float s)              { if (auto* p = Post()) { p->colorGrading = true; p->saturation = s; p->enabled = true; } }
void Scenes::SetLook(int look)                   { if (auto* p = Post()) { p->colorGrading = true; p->look = look; p->enabled = true; } }

bool Scenes::Set(const std::string& setting, const FieldValue& value)
{
    SceneSettings* s = Settings();
    if (!s) { Report("Scenes::Set: this scene has no Scene Settings", nullptr, nullptr); return false; }
    return Comps::SetField(static_cast<Component*>(s), setting, value);
}

FieldValue Scenes::Get(const std::string& setting)
{
    SceneSettings* s = Settings();
    return s ? Comps::GetField(static_cast<Component*>(s), setting) : FieldValue();
}

std::vector<std::string> Scenes::Fields()
{
    SceneSettings* s = Settings();
    return s ? Comps::Fields(static_cast<Component*>(s)) : std::vector<std::string>();
}

// ============================ Skinmesh / Skin Skeleton ===========================
Skinmesh*     Skins::Get(const Brick* b)      { return b ? b->GetComponent<Skinmesh>() : nullptr; }
SkinSkeleton* Skins::Skeleton(const Brick* b) { return b ? b->GetComponent<SkinSkeleton>() : nullptr; }

void Skins::SetFoundation(Brick* b, const std::string& sf)
{
    if (auto* s = Need<Skinmesh>(b, "Skinmesh", "Skins::SetFoundation")) s->foundationPath = sf;
}

int Skins::BoneCount(const Brick* b) { auto* sk = Skeleton(b); return sk ? (int)sk->bones.size() : 0; }

int Skins::FindBone(const Brick* b, const std::string& name)
{
    auto* sk = Need<SkinSkeleton>(b, "Skin Skeleton", "Skins::FindBone");
    return sk ? sk->FindBone(name) : -1;
}

std::string Skins::BoneName(const Brick* b, int i)
{
    auto* sk = Skeleton(b);
    return (sk && i >= 0 && i < (int)sk->bones.size()) ? sk->bones[(size_t)i].name : std::string();
}

// Finds the bone; warns once if the brick or bone is missing
static SkinBone* NeedBone(const Brick* b, const std::string& name, const char* func)
{
    auto* sk = Need<SkinSkeleton>(b, "Skin Skeleton", func);
    if (!sk) return nullptr;
    int i = sk->FindBone(name);
    if (i < 0) {
        static std::set<std::string> warned;
        if (warned.insert(b->name + "/" + name).second) Log::Warn("%s(): no bone '%s' on '%s'", func, name.c_str(), b->name.c_str());
        return nullptr;
    }
    return &sk->bones[(size_t)i];
}

static SkinBone* BoneAt(const Brick* b, int i)
{
    auto* sk = Need<SkinSkeleton>(b, "Skin Skeleton", "Skins (bone by index)");
    return (sk && i >= 0 && i < (int)sk->bones.size()) ? &sk->bones[(size_t)i] : nullptr;
}

vec3 Skins::GetBonePosition(const Brick* b, const std::string& n)                 { auto* x = NeedBone(b, n, "Skins::GetBonePosition"); return x ? x->position : vec3(0.0f); }
void Skins::SetBonePosition(Brick* b, const std::string& n, const vec3& p)        { if (auto* x = NeedBone(b, n, "Skins::SetBonePosition")) x->position = p; }
vec3 Skins::GetBoneRotation(const Brick* b, const std::string& n)                 { auto* x = NeedBone(b, n, "Skins::GetBoneRotation"); return x ? x->rotation : vec3(0.0f); }
void Skins::SetBoneRotation(Brick* b, const std::string& n, const vec3& d)        { if (auto* x = NeedBone(b, n, "Skins::SetBoneRotation")) x->rotation = d; }
void Skins::RotateBone(Brick* b, const std::string& n, const vec3& d)             { if (auto* x = NeedBone(b, n, "Skins::RotateBone")) x->rotation += d; }
void Skins::SetBoneScale(Brick* b, const std::string& n, const vec3& s)           { if (auto* x = NeedBone(b, n, "Skins::SetBoneScale")) x->scale = s; }
vec3 Skins::GetBoneRotation(const Brick* b, int i)                                { auto* x = BoneAt(b, i); return x ? x->rotation : vec3(0.0f); }
void Skins::SetBoneRotation(Brick* b, int i, const vec3& d)                       { if (auto* x = BoneAt(b, i)) x->rotation = d; }
void Skins::SetBonePosition(Brick* b, int i, const vec3& p)                       { if (auto* x = BoneAt(b, i)) x->position = p; }

vec3 Skins::GetBoneWorldPosition(const Brick* b, const std::string& n)
{
    auto* sk = Need<SkinSkeleton>(b, "Skin Skeleton", "Skins::GetBoneWorldPosition");
    return sk ? sk->BoneWorldPosition(sk->FindBone(n)) : vec3(0.0f);
}

void Skins::ResetPose(Brick* b) { if (auto* sk = Need<SkinSkeleton>(b, "Skin Skeleton", "Skins::ResetPose")) sk->ResetToRestPose(); }

// ============================ Sound ==============================================
Sound* Sounds::Get(const Brick* b)                { return b ? b->GetComponent<Sound>() : nullptr; }
void  Sounds::Play(Brick* b)                      { if (auto* s = Need<Sound>(b, "Sound", "Sounds::Play")) s->Play(); }
void  Sounds::Stop(Brick* b)                      { if (auto* s = Need<Sound>(b, "Sound", "Sounds::Stop")) s->Stop(); }
void  Sounds::Pause(Brick* b, bool p)             { if (auto* s = Need<Sound>(b, "Sound", "Sounds::Pause")) s->SetPaused(p); }
bool  Sounds::IsPlaying(const Brick* b)           { auto* s = Need<Sound>(b, "Sound", "Sounds::IsPlaying"); return s && s->IsPlaying(); }
void  Sounds::SetVolume(Brick* b, float v)        { if (auto* s = Need<Sound>(b, "Sound", "Sounds::SetVolume")) s->volume = v; }
void  Sounds::SetClip(Brick* b, const std::string& f) { if (auto* s = Need<Sound>(b, "Sound", "Sounds::SetClip")) { s->soundType = Sound::Normal; s->clip = f; } }
void  Sounds::PlayOneShot(const std::string& file, float volume)
{
    std::string error;
    if (auto clip = Media::LoadClip(file, error)) Audio::Play(clip, volume, false);
    else Log::Error("Sounds::PlayOneShot(%s): %s", file.c_str(), error.c_str());
}

// ============================ Animated Texture ===================================
AnimatedTexture* AnimatedTextures::Get(const Brick* b) { return b ? b->GetComponent<AnimatedTexture>() : nullptr; }
void   AnimatedTextures::Play(Brick* b)           { if (auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::Play")) a->Play(); }
void   AnimatedTextures::Pause(Brick* b)          { if (auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::Pause")) a->Pause(); }
void   AnimatedTextures::Stop(Brick* b)           { if (auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::Stop")) a->Stop(); }
bool   AnimatedTextures::IsPlaying(const Brick* b){ auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::IsPlaying"); return a && a->IsPlaying(); }
double AnimatedTextures::Time(const Brick* b)     { auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::Time"); return a ? a->Time() : 0.0; }
double AnimatedTextures::Duration(const Brick* b) { auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::Duration"); return a ? a->Duration() : 0.0; }
void   AnimatedTextures::SetSpeed(Brick* b, float s) { if (auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::SetSpeed")) a->speed = s; }
void   AnimatedTextures::SetSource(Brick* b, const std::string& f) { if (auto* a = Need<AnimatedTexture>(b, "Animated Texture", "AnimatedTextures::SetSource")) { a->source = f; a->OnValidate(); } }

// ============================ Particle System ====================================
#define BE_PS(fn) auto* p = Need<ParticleSystem>(b, "Particle System", "ParticleSystems::" fn)
ParticleSystem* ParticleSystems::Get(const Brick* b) { return b ? b->GetComponent<ParticleSystem>() : nullptr; }
void ParticleSystems::Play(Brick* b)                 { BE_PS("Play");    if (p) p->Play(); }
void ParticleSystems::Stop(Brick* b, bool clear)     { BE_PS("Stop");    if (p) p->Stop(clear); }
void ParticleSystems::Pause(Brick* b)                { BE_PS("Pause");   if (p) p->Pause(); }
void ParticleSystems::Clear(Brick* b)                { BE_PS("Clear");   if (p) p->Clear(); }
void ParticleSystems::Restart(Brick* b)              { BE_PS("Restart"); if (p) p->Restart(); }
void ParticleSystems::Emit(Brick* b, int n)          { BE_PS("Emit");    if (p) p->Emit(n); }
void ParticleSystems::EmitAt(Brick* b, const vec3& w, int n) { BE_PS("EmitAt"); if (p) p->EmitAt(w, n); }
bool ParticleSystems::IsPlaying(const Brick* b)      { BE_PS("IsPlaying"); return p && p->IsPlaying(); }
bool ParticleSystems::IsAlive(const Brick* b)        { BE_PS("IsAlive");   return p && p->IsAlive(); }
int  ParticleSystems::Count(const Brick* b)          { BE_PS("Count");     return p ? p->ParticleCount() : 0; }
void ParticleSystems::SetEmissionRate(Brick* b, float r)    { BE_PS("SetEmissionRate");  if (p) { p->emission.rateOverTime = r; p->emission.enabled = true; } }
void ParticleSystems::SetStartColor(Brick* b, const vec4& c){ BE_PS("SetStartColor");    if (p) { p->main.startColor = c; p->main.randomColor = false; } }
void ParticleSystems::SetStartSize(Brick* b, float s)       { BE_PS("SetStartSize");     if (p) p->main.startSize = vec2(s); }
void ParticleSystems::SetStartSpeed(Brick* b, float s)      { BE_PS("SetStartSpeed");    if (p) p->main.startSpeed = vec2(s); }
void ParticleSystems::SetStartLifetime(Brick* b, float s)   { BE_PS("SetStartLifetime"); if (p) p->main.startLifetime = vec2(std::max(0.01f, s)); }
void ParticleSystems::SetGravity(Brick* b, float g)         { BE_PS("SetGravity");       if (p) p->main.gravity = g; }
void ParticleSystems::SetLooping(Brick* b, bool l)          { BE_PS("SetLooping");       if (p) p->main.looping = l; }
void ParticleSystems::SetSimulationSpeed(Brick* b, float s) { BE_PS("SetSimulationSpeed"); if (p) p->main.simulationSpeed = s; }
void ParticleSystems::SetMaterial(Brick* b, const std::string& m) { BE_PS("SetMaterial"); if (p) p->renderer.material = m; }
#undef BE_PS

// ============================ Animator ===========================================
Animator* Animators::Get(const Brick* b) { return b ? b->GetComponent<Animator>() : nullptr; }
void  Animators::SetFloat(Brick* b, const std::string& p, float v) { if (auto* a = Need<Animator>(b, "Animator", "Animators::SetFloat")) a->SetFloat(p, v); }
void  Animators::SetInt(Brick* b, const std::string& p, int v)     { if (auto* a = Need<Animator>(b, "Animator", "Animators::SetInt")) a->SetInt(p, v); }
void  Animators::SetBool(Brick* b, const std::string& p, bool v)   { if (auto* a = Need<Animator>(b, "Animator", "Animators::SetBool")) a->SetBool(p, v); }
void  Animators::SetTrigger(Brick* b, const std::string& p)        { if (auto* a = Need<Animator>(b, "Animator", "Animators::SetTrigger")) a->SetTrigger(p); }
float Animators::GetFloat(const Brick* b, const std::string& p)    { auto* a = Need<Animator>(b, "Animator", "Animators::GetFloat"); return a ? a->GetFloat(p) : 0.0f; }
void  Animators::Play(Brick* b, const std::string& s, float f)     { if (auto* a = Need<Animator>(b, "Animator", "Animators::Play")) a->Play(s, f); }
void  Animators::Stop(Brick* b)                                    { if (auto* a = Need<Animator>(b, "Animator", "Animators::Stop")) a->Stop(); }
std::string Animators::CurrentState(const Brick* b)                { auto* a = Need<Animator>(b, "Animator", "Animators::CurrentState"); return a ? a->CurrentState() : std::string(); }
void  Animators::SetSpeed(Brick* b, float s)                       { if (auto* a = Need<Animator>(b, "Animator", "Animators::SetSpeed")) a->speed = s; }

} // namespace BE
