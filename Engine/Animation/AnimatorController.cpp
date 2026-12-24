// AnimatorController.cpp - see AnimatorController.h.
#include "Animation/AnimatorController.h"
#include "Core/Files.h"
#include "Scene/Brick.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include <sstream>
#include <fstream>
#include <filesystem>
#include <unordered_map>
#include <algorithm>
#include <cmath>

namespace BE {

bool AnimatorController::Load(const std::string& file)
{
    std::string inText_;   // the game archive first (built games), then the disk
    bool inFound_ = Files::ReadAll(file, inText_);
    std::istringstream in(inText_);
    if (!inFound_) return false;
    try {
        Json j = Json::parse(in);
        parameters.clear(); states.clear(); transitions.clear();
        for (auto& p : j.value("parameters", Json::array()))
            parameters.push_back({ p.value("name", std::string()), p.value("type", 0), p.value("default", 0.0f) });
        for (auto& s : j.value("states", Json::array())) {
            AnimState st;
            st.name = s.value("name", std::string("State"));
            st.animation = s.value("animation", std::string());
            st.speed = s.value("speed", 1.0f);
            if (s.contains("position") && s["position"].size() == 2) st.position = vec2(s["position"][0].get<float>(), s["position"][1].get<float>());
            states.push_back(st);
        }
        for (auto& t : j.value("transitions", Json::array())) {
            AnimTransition tr;
            tr.from = t.value("from", std::string()); tr.to = t.value("to", std::string());
            tr.duration = t.value("duration", 0.2f);
            tr.hasExitTime = t.value("hasExitTime", false);
            tr.exitTime = t.value("exitTime", 1.0f);
            for (auto& c : t.value("conditions", Json::array()))
                tr.conditions.push_back({ c.value("parameter", std::string()), c.value("op", 0), c.value("value", 0.0f) });
            transitions.push_back(tr);
        }
        defaultState = j.value("default", states.empty() ? std::string() : states[0].name);
    } catch (const std::exception& e) { Log::Error("Animation Controller %s: %s", file.c_str(), e.what()); return false; }
    path = file;
    return true;
}

bool AnimatorController::Save(const std::string& file)
{
    std::string target = file.empty() ? path : file;
    if (target.empty()) return false;
    Json j;
    j["format"] = "AnimationController";
    j["default"] = defaultState;
    Json ps = Json::array(), ss = Json::array(), ts = Json::array();
    for (auto& p : parameters) ps.push_back({ {"name", p.name}, {"type", p.type}, {"default", p.defaultValue} });
    for (auto& s : states) ss.push_back({ {"name", s.name}, {"animation", s.animation}, {"speed", s.speed}, {"position", { s.position.x, s.position.y }} });
    for (auto& t : transitions) {
        Json cs = Json::array();
        for (auto& c : t.conditions) cs.push_back({ {"parameter", c.parameter}, {"op", c.op}, {"value", c.value} });
        ts.push_back({ {"from", t.from}, {"to", t.to}, {"duration", t.duration}, {"hasExitTime", t.hasExitTime}, {"exitTime", t.exitTime}, {"conditions", cs} });
    }
    j["parameters"] = ps; j["states"] = ss; j["transitions"] = ts;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(target).parent_path(), ec);
    if (!Files::WriteAtomic(target, j.dump(2) + "\n")) return false;
    path = target;
    return true;
}

AnimState* AnimatorController::FindState(const std::string& n)
{
    for (auto& s : states) if (s.name == n) return &s;
    return nullptr;
}

AnimParameter* AnimatorController::FindParameter(const std::string& n)
{
    for (auto& p : parameters) if (p.name == n) return &p;
    return nullptr;
}

namespace ControllerFiles {
struct Entry { std::shared_ptr<AnimatorController> c; std::filesystem::file_time_type time; };
static std::unordered_map<std::string, Entry> g_files;
std::shared_ptr<AnimatorController> Get(const std::string& path)
{
    if (path.empty()) return nullptr;
    std::error_code ec;
    auto t = std::filesystem::last_write_time(path, ec);
    if (ec) return nullptr;
    auto it = g_files.find(path);
    if (it != g_files.end() && it->second.time == t) return it->second.c;
    auto c = std::make_shared<AnimatorController>();
    if (!c->Load(path)) return nullptr;
    g_files[path] = { c, t };
    return c;
}
}

// ================================ runtime =====================================
void AnimatorRuntime::SetController(std::shared_ptr<AnimatorController> c)
{
    bool changed = c != m_controller;
    m_controller = std::move(c);
    if (!m_controller) return;
    for (auto& p : m_controller->parameters) if (!m_values.count(p.name)) m_values[p.name] = p.type == AnimParameter::Trigger ? 0.0f : p.defaultValue;
    if (changed || !m_controller->FindState(m_state)) { m_state = m_controller->defaultState; m_next.clear(); m_time = 0.0f; }
}

void AnimatorRuntime::SetSingleClip(std::shared_ptr<AnimationClip> clip) { m_single = std::move(clip); }

std::shared_ptr<AnimationClip> AnimatorRuntime::ClipFor(const std::string& state) const
{
    if (!m_controller) return m_single;
    for (auto& s : m_controller->states) if (s.name == state) return AnimationFiles::Get(s.animation);
    return nullptr;
}

float AnimatorRuntime::NormalizedTime() const
{
    auto clip = ClipFor(m_state);
    return (clip && clip->length > 0) ? m_time / clip->length : 0.0f;
}

bool AnimatorRuntime::ConditionsMet(const AnimTransition& t) const
{
    if (t.hasExitTime && NormalizedTime() < t.exitTime) return false;
    if (!t.hasExitTime && t.conditions.empty()) return false;          // would fire every frame
    for (const AnimCondition& c : t.conditions) {
        float v = GetFloat(c.parameter);
        bool ok = false;
        switch (c.op) {
            case AnimCondition::Greater:   ok = v > c.value; break;
            case AnimCondition::Less:      ok = v < c.value; break;
            case AnimCondition::Equals:    ok = std::fabs(v - c.value) < 1e-4f; break;
            case AnimCondition::NotEquals: ok = std::fabs(v - c.value) >= 1e-4f; break;
            case AnimCondition::IsTrue:    ok = v > 0.5f; break;
            case AnimCondition::IsFalse:   ok = v <= 0.5f; break;
        }
        if (!ok) return false;
    }
    return true;
}

void AnimatorRuntime::ConsumeTriggers(const AnimTransition& t)
{
    if (!m_controller) return;
    for (const AnimCondition& c : t.conditions)
        if (const AnimParameter* p = m_controller->FindParameter(c.parameter))
            if (p->type == AnimParameter::Trigger) m_values[c.parameter] = 0.0f;
}

void AnimatorRuntime::Play(const std::string& state, float crossfade)
{
    if (crossfade > 0.0f && !m_state.empty()) { m_next = state; m_nextTime = 0.0f; m_fadeTime = 0.0f; m_fadeDuration = crossfade; }
    else { m_state = state; m_next.clear(); m_time = 0.0f; }
}

void AnimatorRuntime::Update(float dt, Brick* root)
{
    if (m_controller) {
        auto speedOf = [&](const std::string& s) { const AnimState* st = m_controller->FindState(s); return st ? st->speed : 1.0f; };
        m_time += dt * speedOf(m_state);
        if (!m_next.empty()) {
            m_nextTime += dt * speedOf(m_next);
            m_fadeTime += dt;
            if (m_fadeTime >= m_fadeDuration) { m_state = m_next; m_time = m_nextTime; m_next.clear(); }
        } else {
            for (const AnimTransition& t : m_controller->transitions) {
                if (t.from != m_state && t.from != AnimatorController::AnyState) continue;
                if (t.to == m_state && t.from == AnimatorController::AnyState) continue;
                if (!m_controller->FindState(t.to) || !ConditionsMet(t)) continue;
                ConsumeTriggers(t);
                Play(t.to, t.duration);
                break;
            }
        }
    } else if (m_single) {
        m_time += dt;
    }
    ApplyPose(root);
}

static float ClipTime(const AnimationClip& clip, float t)
{
    if (clip.length <= 0.0f) return 0.0f;
    return clip.loop ? std::fmod(t, clip.length) : std::min(t, clip.length);
}

void AnimatorRuntime::ApplyPose(Brick* root)
{
    auto a = ClipFor(m_state);
    if (!a) return;
    if (m_next.empty()) { a->Apply(root, ClipTime(*a, m_time)); return; }
    // crossfade: blend every property the two clips have
    auto b = ClipFor(m_next);
    float f = std::clamp(FadeProgress(), 0.0f, 1.0f);
    float ta = ClipTime(*a, m_time), tb = b ? ClipTime(*b, m_nextTime) : 0.0f;
    for (const AnimTrack& t : a->tracks) {
        Brick* br = AnimProperty::Resolve(root, t.path);
        if (!br || t.keys.empty()) continue;
        float va[4], vb[4];
        t.Sample(ta, va);
        const AnimTrack* other = nullptr;
        if (b) for (const AnimTrack& u : b->tracks) if (u.path == t.path && u.property == t.property) { other = &u; break; }
        if (other && !other->keys.empty()) other->Sample(tb, vb); else { for (int i = 0; i < 4; ++i) vb[i] = va[i]; }
        float out[4];
        for (int i = 0; i < 4; ++i) out[i] = t.stepped ? (f < 0.5f ? va[i] : vb[i]) : va[i] + (vb[i] - va[i]) * f;
        AnimProperty::Set(br, t.property, out);
    }
    if (b)
        for (const AnimTrack& u : b->tracks) {                      // tracks only the new state has
            bool inA = false;
            for (const AnimTrack& t : a->tracks) if (t.path == u.path && t.property == u.property) { inA = true; break; }
            if (inA || u.keys.empty()) continue;
            Brick* br = AnimProperty::Resolve(root, u.path);
            float cur[4], vb[4], out[4];
            if (!br || !AnimProperty::Get(br, u.property, cur)) continue;
            u.Sample(tb, vb);
            for (int i = 0; i < 4; ++i) out[i] = u.stepped ? (f < 0.5f ? cur[i] : vb[i]) : cur[i] + (vb[i] - cur[i]) * f;
            AnimProperty::Set(br, u.property, out);
        }
}

} // namespace BE
