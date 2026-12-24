// Animation.cpp - see Animation.h.
#include "Animation/Animation.h"
#include "Core/Files.h"
#include "Scene/Brick.h"
#include "Scene/Component.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include <sstream>
#include <algorithm>
#include <fstream>
#include <filesystem>
#include <unordered_map>
#include <cmath>
#include <cstring>

namespace BE {

// ================================ tracks ======================================
void AnimTrack::Sample(float t, float out[4]) const
{
    for (int i = 0; i < 4; ++i) out[i] = 0.0f;
    if (keys.empty()) return;
    if (t <= keys.front().time) { memcpy(out, keys.front().v, sizeof(float) * 4); return; }
    if (t >= keys.back().time)  { memcpy(out, keys.back().v, sizeof(float) * 4); return; }
    auto it = std::upper_bound(keys.begin(), keys.end(), t, [](float x, const AnimKey& k) { return x < k.time; });
    const AnimKey& b = *it;
    const AnimKey& a = *(it - 1);
    if (stepped) { memcpy(out, a.v, sizeof(float) * 4); return; }
    float f = (b.time > a.time) ? (t - a.time) / (b.time - a.time) : 0.0f;
    for (int i = 0; i < 4; ++i) out[i] = a.v[i] + (b.v[i] - a.v[i]) * f;
}

void AnimTrack::SetKey(float t, const float v[4])
{
    for (AnimKey& k : keys)
        if (std::fabs(k.time - t) < 1e-4f) { memcpy(k.v, v, sizeof(float) * 4); return; }
    AnimKey k; k.time = t; memcpy(k.v, v, sizeof(float) * 4);
    keys.insert(std::upper_bound(keys.begin(), keys.end(), t, [](float x, const AnimKey& a) { return x < a.time; }), k);
}

std::string AnimTrack::Label() const { return path.empty() ? property : path + ": " + property; }

// ================================ clips =======================================
bool AnimationClip::Load(const std::string& file)
{
    std::string inText_;   // the game archive first (built games), then the disk
    bool inFound_ = Files::ReadAll(file, inText_);
    std::istringstream in(inText_);
    if (!inFound_) return false;
    try {
        Json j = Json::parse(in);
        length = j.value("length", 1.0f);
        frameRate = j.value("frameRate", 30.0f);
        loop = j.value("loop", true);
        tracks.clear();
        for (auto& t : j.value("tracks", Json::array())) {
            AnimTrack tr;
            tr.path = t.value("path", std::string());
            tr.property = t.value("property", std::string());
            tr.components = std::clamp(t.value("components", 1), 1, 4);
            tr.stepped = t.value("stepped", false);
            for (auto& k : t.value("keys", Json::array())) {
                if (!k.is_array() || k.empty()) continue;
                AnimKey key; key.time = k[0].get<float>();
                for (size_t i = 1; i < k.size() && i <= 4; ++i) key.v[i - 1] = k[i].get<float>();
                tr.keys.push_back(key);
            }
            std::sort(tr.keys.begin(), tr.keys.end(), [](const AnimKey& a, const AnimKey& b) { return a.time < b.time; });
            tracks.push_back(tr);
        }
    } catch (const std::exception& e) { Log::Error("Animation %s: %s", file.c_str(), e.what()); return false; }
    path = file;
    return true;
}

bool AnimationClip::Save(const std::string& file)
{
    std::string target = file.empty() ? path : file;
    if (target.empty()) return false;
    Json j;
    j["format"] = "Animation";
    j["length"] = length;
    j["frameRate"] = frameRate;
    j["loop"] = loop;
    Json ts = Json::array();
    for (const AnimTrack& t : tracks) {
        Json jt;
        jt["path"] = t.path; jt["property"] = t.property; jt["components"] = t.components; jt["stepped"] = t.stepped;
        Json ks = Json::array();
        for (const AnimKey& k : t.keys) {
            Json a = Json::array(); a.push_back(k.time);
            for (int i = 0; i < t.components; ++i) a.push_back(k.v[i]);
            ks.push_back(a);
        }
        jt["keys"] = ks;
        ts.push_back(jt);
    }
    j["tracks"] = ts;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(target).parent_path(), ec);
    if (!Files::WriteAtomic(target, j.dump(1) + "\n")) return false;
    path = target;
    return true;
}

AnimTrack* AnimationClip::Find(const std::string& p, const std::string& prop)
{
    for (AnimTrack& t : tracks) if (t.path == p && t.property == prop) return &t;
    return nullptr;
}

AnimTrack& AnimationClip::GetOrAdd(const std::string& p, const std::string& prop, int comps, bool stepped)
{
    if (AnimTrack* t = Find(p, prop)) return *t;
    AnimTrack t; t.path = p; t.property = prop; t.components = comps; t.stepped = stepped;
    tracks.push_back(t);
    return tracks.back();
}

void AnimationClip::Apply(Brick* root, float time) const
{
    for (const AnimTrack& t : tracks) {
        if (t.keys.empty()) continue;
        Brick* b = AnimProperty::Resolve(root, t.path);
        if (!b) continue;
        float v[4];
        t.Sample(time, v);
        AnimProperty::Set(b, t.property, v);
    }
}

// ============================== properties =====================================
namespace AnimProperty {

// Walks a component's Inspector fields: lists them, or reads / writes one by its path
class Access : public Reflector {
public:
    enum Mode { ListAll, Get, Set };
    Access(Mode m, const std::string& field, float* value) : m_mode(m), m_field(field), m_value(value) {}
    std::vector<AnimProperty::Info> found;   // (qualified: Reflector has an Info() too)
    bool hit = false;
    int  comps = 1;
    bool stepped = false;

    void Field(const char* n, bool& v, const FieldOptions& o) override        { float f[4] = { v ? 1.0f : 0.0f }; if (Visit(n, f, 1, true, o)) v = f[0] > 0.5f; }
    void Field(const char* n, int& v, const FieldOptions& o) override         { float f[4] = { (float)v }; if (Visit(n, f, 1, true, o)) v = (int)std::lround(f[0]); }
    void Field(const char* n, float& v, const FieldOptions& o) override       { float f[4] = { v }; if (Visit(n, f, 1, false, o)) v = f[0]; }
    void Field(const char* n, vec2& v, const FieldOptions& o) override        { float f[4] = { v.x, v.y }; if (Visit(n, f, 2, false, o)) v = vec2(f[0], f[1]); }
    void Field(const char* n, vec3& v, const FieldOptions& o) override        { float f[4] = { v.x, v.y, v.z }; if (Visit(n, f, 3, false, o)) v = vec3(f[0], f[1], f[2]); }
    void Field(const char* n, vec4& v, const FieldOptions& o) override        { float f[4] = { v.x, v.y, v.z, v.w }; if (Visit(n, f, 4, false, o)) v = vec4(f[0], f[1], f[2], f[3]); }
    void Field(const char*, std::string&, const FieldOptions&) override {}    // text can't be animated
    void Enum(const char* n, int& v, std::initializer_list<const char*>) override { float f[4] = { (float)v }; if (Visit(n, f, 1, true, {})) v = (int)std::lround(f[0]); }
    void Asset(const char*, std::string&, const char*) override {}
    void BrickRef(const char*, uint64_t&) override {}
    void Properties(const char* n, std::map<std::string, vec4>& values, const std::vector<ShaderProperty>& props) override {
        for (const ShaderProperty& p : props) {
            if (p.type == ShaderProperty::Texture) continue;
            auto it = values.find(p.name);
            vec4 v = it != values.end() ? it->second : p.defaultValue;
            float f[4] = { v.x, v.y, v.z, v.w };
            int c = p.type == ShaderProperty::Float ? 1 : p.type == ShaderProperty::Vec2 ? 2 : p.type == ShaderProperty::Vec3 ? 3 : 4;
            if (Visit((std::string(n) + "/" + p.name).c_str(), f, c, false, {})) values[p.name] = vec4(f[0], f[1], f[2], f[3]);
        }
    }
    void Textures(const char*, std::map<std::string, std::string>&, const std::vector<ShaderProperty>&) override {}
    bool BeginList(const char* n, size_t&) override { m_prefix.push_back(n); return true; }
    bool BeginElement(size_t i, const char* label) override { m_prefix.push_back(label && *label ? label : std::to_string(i)); return true; }
    void EndElement() override { m_prefix.pop_back(); }
    void EndList() override { m_prefix.pop_back(); }
private:
    bool Visit(const char* name, float* f, int c, bool step, const FieldOptions& o)
    {
        if (o.readOnly) return false;
        std::string full;
        for (auto& p : m_prefix) full += p + "/";
        full += name;
        if (m_mode == ListAll) {
            AnimProperty::Info i; i.property = full; i.components = c; i.stepped = step;
            memcpy(i.value, f, sizeof(float) * 4);
            found.push_back(i);
            return false;
        }
        if (hit || full != m_field) return false;
        hit = true; comps = c; stepped = step;
        if (m_mode == Get) { memcpy(m_value, f, sizeof(float) * 4); return false; }
        memcpy(f, m_value, sizeof(float) * 4);
        return true;
    }
    Mode m_mode;
    std::string m_field;
    float* m_value;
    std::vector<std::string> m_prefix;
};

static Component* FindComponent(Brick* b, const std::string& type)
{
    for (auto& c : b->GetComponents()) if (type == c->TypeName()) return c.get();
    return nullptr;
}

std::vector<Info> List(Brick* b)
{
    std::vector<Info> out;
    if (!b) return out;
    auto add = [&](const std::string& p, int c, bool s, const float* v) { Info i; i.property = p; i.components = c; i.stepped = s; memcpy(i.value, v, sizeof(float) * c); out.push_back(i); };
    float t[4];
    t[0] = b->transform.position.x; t[1] = b->transform.position.y; t[2] = b->transform.position.z; add("Transform/Position", 3, false, t);
    t[0] = b->transform.rotation.x; t[1] = b->transform.rotation.y; t[2] = b->transform.rotation.z; add("Transform/Rotation", 3, false, t);
    t[0] = b->transform.scale.x;    t[1] = b->transform.scale.y;    t[2] = b->transform.scale.z;    add("Transform/Scale", 3, false, t);
    t[0] = b->active ? 1.0f : 0.0f; add("Brick/Active", 1, true, t);
    for (auto& c : b->GetComponents()) {
        std::string type = c->TypeName();
        t[0] = c->enabled ? 1.0f : 0.0f; add(type + "/Enabled", 1, true, t);
        Access a(Access::ListAll, "", nullptr);
        c->Reflect(a);
        for (AnimProperty::Info& i : a.found) { i.property = type + "/" + i.property; out.push_back(i); }
    }
    return out;
}

bool Get(Brick* b, const std::string& prop, float out[4], int* comps, bool* stepped)
{
    if (!b) return false;
    for (int i = 0; i < 4; ++i) out[i] = 0.0f;
    auto done = [&](int c, bool s) { if (comps) *comps = c; if (stepped) *stepped = s; return true; };
    if (prop == "Transform/Position") { out[0] = b->transform.position.x; out[1] = b->transform.position.y; out[2] = b->transform.position.z; return done(3, false); }
    if (prop == "Transform/Rotation") { out[0] = b->transform.rotation.x; out[1] = b->transform.rotation.y; out[2] = b->transform.rotation.z; return done(3, false); }
    if (prop == "Transform/Scale")    { out[0] = b->transform.scale.x;    out[1] = b->transform.scale.y;    out[2] = b->transform.scale.z;    return done(3, false); }
    if (prop == "Brick/Active")       { out[0] = b->active ? 1.0f : 0.0f; return done(1, true); }
    size_t slash = prop.find('/');
    if (slash == std::string::npos) return false;
    Component* c = FindComponent(b, prop.substr(0, slash));
    if (!c) return false;
    std::string field = prop.substr(slash + 1);
    if (field == "Enabled") { out[0] = c->enabled ? 1.0f : 0.0f; return done(1, true); }
    Access a(Access::Get, field, out);
    c->Reflect(a);
    return a.hit ? done(a.comps, a.stepped) : false;
}

bool Set(Brick* b, const std::string& prop, const float v[4])
{
    if (!b) return false;
    if (prop == "Transform/Position") { b->transform.position = vec3(v[0], v[1], v[2]); return true; }
    if (prop == "Transform/Rotation") { b->transform.rotation = vec3(v[0], v[1], v[2]); return true; }
    if (prop == "Transform/Scale")    { b->transform.scale = vec3(v[0], v[1], v[2]); return true; }
    if (prop == "Brick/Active")       { b->active = v[0] > 0.5f; return true; }
    size_t slash = prop.find('/');
    if (slash == std::string::npos) return false;
    Component* c = FindComponent(b, prop.substr(0, slash));
    if (!c) return false;
    std::string field = prop.substr(slash + 1);
    if (field == "Enabled") { c->enabled = v[0] > 0.5f; return true; }
    float tmp[4] = { v[0], v[1], v[2], v[3] };
    Access a(Access::Set, field, tmp);
    c->Reflect(a);
    return a.hit;
}

Brick* Resolve(Brick* root, const std::string& path)
{
    if (!root || path.empty()) return root;
    Brick* b = root;
    size_t start = 0;
    while (b && start <= path.size()) {
        size_t end = path.find('/', start);
        std::string name = path.substr(start, end == std::string::npos ? std::string::npos : end - start);
        Brick* next = nullptr;
        for (Brick* c : b->GetChildren()) if (c->name == name) { next = c; break; }
        b = next;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return b;
}

std::string PathOf(const Brick* root, const Brick* b)
{
    std::string p;
    while (b && b != root) { p = p.empty() ? b->name : b->name + "/" + p; b = b->GetParent(); }
    return b == root ? p : std::string();
}

} // namespace AnimProperty

// ================================ files =======================================
namespace AnimationFiles {
struct Entry { std::shared_ptr<AnimationClip> clip; std::filesystem::file_time_type time; };
static std::unordered_map<std::string, Entry> g_files;

std::shared_ptr<AnimationClip> Get(const std::string& path)
{
    if (path.empty()) return nullptr;
    std::error_code ec;
    auto t = std::filesystem::last_write_time(path, ec);
    if (ec) return nullptr;
    auto it = g_files.find(path);
    if (it != g_files.end() && it->second.time == t) return it->second.clip;
    auto clip = std::make_shared<AnimationClip>();
    if (!clip->Load(path)) return nullptr;
    g_files[path] = { clip, t };
    return clip;
}

void Forget(const std::string& path) { g_files.erase(path); }
} // namespace AnimationFiles

} // namespace BE
