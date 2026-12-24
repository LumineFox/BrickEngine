// =============================================================================
//  AnimationPanel.cpp  -  the "Animation Controller" tab.
//
//  Animation page: pick a brick (selection), pick or create an animation (.anim),
//    then press Record and change anything (move / rotate in the Scene view, change
//    Inspector values, switch components on/off, pose Skin Skeleton bones): keys are
//    added at the current time. Or "Add Property" for a track by hand. Scrub the
//    ruler, drag keys, double-click a row to add a key, right-click a key to delete.
//  Controller page: the state graph of a .controller - right-click to add states and
//    transitions, drag states around, parameters on the left, details on the right.
//    While playing it shows the live state and lets you change parameters.
// =============================================================================
#include "EditorApp.h"
#include "Animation/AnimatorController.h"
#include "Scene/SceneSerializer.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <map>

namespace BE {
namespace fs = std::filesystem;

static std::vector<std::string> FilesWithExtension(const char* ext)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : fs::recursive_directory_iterator("Assets", ec))
        if (e.is_regular_file(ec) && e.path().extension() == ext) out.push_back(e.path().generic_string());
    std::sort(out.begin(), out.end());
    return out;
}

static std::string SafeName(std::string s)
{
    for (auto& c : s) if (!std::isalnum((unsigned char)c) && c != '_' && c != '-') c = '_';
    return s.empty() ? "Animation" : s;
}

static std::string UniquePath(const std::string& dir, const std::string& name, const char* ext)
{
    std::string p = dir + "/" + name + ext;
    for (int i = 2; fs::exists(p); ++i) p = dir + "/" + name + "_" + std::to_string(i) + ext;
    return p;
}

// Every brick from root down (root first)
static void CollectTree(Brick* b, std::vector<Brick*>& out) { out.push_back(b); for (Brick* c : b->GetChildren()) CollectTree(c, out); }

// Finds a component by type name (plugin types aren't known to the editor)
static Component* FindComp(Brick* b, const char* type)
{
    for (auto& c : b->GetComponents()) if (std::string(c->TypeName()) == type) return c.get();
    return nullptr;
}
static std::string ReadStringField(Component* c, const char* field)
{
    Json d; JsonWriter w(d); c->Reflect(w);
    return d.value(field, std::string());
}
static void WriteFields(Component* c, const Json& data) { JsonReader r(data); c->Reflect(r); c->OnValidate(); }

float AnimationPanel::Snap(float t) const
{
    float fr = m_clip ? std::max(1.0f, m_clip->frameRate) : 30.0f;
    return std::max(0.0f, std::round(t * fr) / fr);
}

void AnimationPanel::OpenClip(const std::string& path)
{
    m_clipPath = path;
    m_clip = std::make_shared<AnimationClip>();
    if (!m_clip->Load(path)) { m_clip->path = path; }
    m_selTrack = m_selKey = -1;
    m_page = 0;
    m_timeChanged = true;
}

void AnimationPanel::OpenController(const std::string& path)
{
    m_ctrlPath = path;
    m_ctrl = std::make_shared<AnimatorController>();
    m_ctrl->Load(path);
    m_selState = m_selTransition = -1;
    m_requestPage = 1;
}

void AnimationPanel::SaveClip()
{
    if (!m_clip || m_clipPath.empty()) return;
    m_clip->Save(m_clipPath);
    AnimationFiles::Forget(m_clipPath);
}

void AnimationPanel::SaveController()
{
    if (!m_ctrl || m_ctrlPath.empty()) return;
    m_ctrl->Save(m_ctrlPath);
}

// ---- preview: remember the pose, put it back afterwards ----
void AnimationPanel::StartPreview(EditorApp& app, Brick* target)
{
    if (m_previewing || !target || app.IsPlaying()) return;
    std::vector<Brick*> tree; CollectTree(target, tree);
    Json all = Json::array();
    for (Brick* b : tree) {
        Json jb;
        jb["id"] = b->id;
        jb["p"] = { b->transform.position.x, b->transform.position.y, b->transform.position.z };
        jb["r"] = { b->transform.rotation.x, b->transform.rotation.y, b->transform.rotation.z };
        jb["s"] = { b->transform.scale.x, b->transform.scale.y, b->transform.scale.z };
        jb["a"] = b->active;
        Json comps = Json::array();
        for (auto& c : b->GetComponents()) { Json d; JsonWriter w(d); c->Reflect(w); comps.push_back({ {"type", c->TypeName()}, {"enabled", c->enabled}, {"data", d} }); }
        jb["c"] = comps;
        all.push_back(jb);
    }
    m_restoreJson = all.dump();
    m_previewing = true;
    m_previewTarget = target->id;
}

void AnimationPanel::StopPreview(EditorApp& app)
{
    if (!m_previewing) return;
    m_previewing = false;
    m_playing = false;
    m_recording = false;
    try {
        for (auto& jb : Json::parse(m_restoreJson)) {
            Brick* b = app.scene.Find(jb["id"].get<uint64_t>());
            if (!b) continue;
            b->transform.position = vec3(jb["p"][0], jb["p"][1], jb["p"][2]);
            b->transform.rotation = vec3(jb["r"][0], jb["r"][1], jb["r"][2]);
            b->transform.scale    = vec3(jb["s"][0], jb["s"][1], jb["s"][2]);
            b->active = jb["a"].get<bool>();
            const auto& comps = b->GetComponents();
            size_t i = 0;
            for (auto& jc : jb["c"]) {
                if (i < comps.size() && jc["type"].get<std::string>() == comps[i]->TypeName()) {
                    comps[i]->enabled = jc["enabled"].get<bool>();
                    JsonReader r(jc["data"]);
                    comps[i]->Reflect(r);
                }
                ++i;
            }
        }
    } catch (...) {}
    m_restoreJson.clear();
}

// A snapshot of every animatable value under the brick: "path|property" -> numbers
static std::string Snapshot(Brick* root)
{
    std::vector<Brick*> tree; CollectTree(root, tree);
    Json j = Json::object();
    for (Brick* b : tree) {
        std::string path = AnimProperty::PathOf(root, b);
        for (auto& p : AnimProperty::List(b)) {
            Json v = Json::array();
            for (int i = 0; i < p.components; ++i) v.push_back(p.value[i]);
            j[path + "|" + p.property] = { {"v", v}, {"c", p.components}, {"s", p.stepped} };
        }
    }
    return j.dump();
}

void AnimationPanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("Animation Controller", &app.showAnimation)) { ImGui::End(); return; }
    Brick* sel = app.Selected();
    if (sel && sel->id != m_targetId) {                      // a different brick: stop previewing the old one
        StopPreview(app);
        m_targetId = sel->id;
        // its Animator decides which clip / controller to show
        if (Component* anim = FindComp(sel, "Animator")) {
            std::string ctrl = ReadStringField(anim, "Controller"), clip = ReadStringField(anim, "Animation");
            if (!ctrl.empty()) { m_ctrlPath = ctrl; m_ctrl = std::make_shared<AnimatorController>(); m_ctrl->Load(ctrl); }
            if (!clip.empty()) OpenClip(clip);
            else if (m_ctrl && !m_ctrl->states.empty()) {
                const AnimState* def = m_ctrl->FindState(m_ctrl->defaultState);
                if (def && !def->animation.empty()) OpenClip(def->animation);
            }
        }
    }
    Brick* target = app.scene.Find(m_targetId);

    if (ImGui::BeginTabBar("##animPages")) {
        ImGuiTabItemFlags f0 = m_requestPage == 0 ? ImGuiTabItemFlags_SetSelected : 0, f1 = m_requestPage == 1 ? ImGuiTabItemFlags_SetSelected : 0;
        m_requestPage = -1;
        if (ImGui::BeginTabItem("Animation", nullptr, f0))  { m_page = 0; DrawAnimationPage(app, target); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("Controller", nullptr, f1)) { m_page = 1; DrawControllerPage(app, target); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// =============================== Animation page ==================================
void AnimationPanel::DrawAnimationPage(EditorApp& app, Brick* target)
{
    if (!target) { ImGui::TextDisabled("Select a brick to animate it (it and the bricks under it)."); return; }
    bool playMode = app.IsPlaying();

    // ---- which animation ----
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Brick: %s", target->name.c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260);
    if (ImGui::BeginCombo("##clip", m_clipPath.empty() ? "(pick an animation)" : m_clipPath.c_str())) {
        for (auto& f : FilesWithExtension(".anim")) if (ImGui::Selectable(f.c_str(), f == m_clipPath)) { StopPreview(app); OpenClip(f); }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New Animation")) {
        StopPreview(app);
        std::string path = UniquePath("Assets/Animations", SafeName(target->name), ".anim");
        AnimationClip c; c.length = 1.0f; c.Save(path);
        OpenClip(path);
        // give the brick an Animator playing it (if it has none)
        if (!FindComp(target, "Animator") && ComponentRegistry::Find("Animator")) {
            app.RecordUndo();
            if (Component* a = target->AddComponent("Animator")) WriteFields(a, Json{ {"Animation", path} });
            app.MarkDirty();
        }
        Log::Info("Created %s", path.c_str());
    }
    if (!m_clip) { ImGui::TextDisabled("Pick an animation (.anim) or make a new one."); return; }
    if (playMode) ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), "Playing: editing is off (stop Play mode to record).");

    // ---- transport + settings ----
    ImGui::BeginDisabled(playMode);
    if (ImGui::Button("|<")) { m_time = 0; m_timeChanged = true; }
    ImGui::SameLine();
    if (ImGui::Button(m_playing ? "Pause" : "Play")) { m_playing = !m_playing; if (m_playing) StartPreview(app, target); }
    ImGui::SameLine();
    if (ImGui::Button(">|")) { m_time = m_clip->length; m_timeChanged = true; }
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, m_recording ? ImVec4(0.75f, 0.15f, 0.15f, 1) : ImGui::GetStyleColorVec4(ImGuiCol_Button));
    if (ImGui::Button(m_recording ? "Recording..." : "Record")) {
        m_recording = !m_recording;
        if (m_recording) { StartPreview(app, target); m_playing = false; m_timeChanged = true; }
    }
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("While recording, anything you change on this brick (or under it)\nbecomes a key at the current time.");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    if (ImGui::DragFloat("##time", &m_time, 0.01f, 0.0f, m_clip->length, "%.2f s")) { m_timeChanged = true; StartPreview(app, target); }
    ImGui::SameLine(); ImGui::SetNextItemWidth(80);
    if (ImGui::DragFloat("Length", &m_clip->length, 0.05f, 0.05f, 600.0f, "%.2f s")) SaveClip();
    ImGui::SameLine(); ImGui::SetNextItemWidth(60);
    int fps = (int)m_clip->frameRate;
    if (ImGui::DragInt("FPS", &fps, 1, 1, 240)) { m_clip->frameRate = (float)fps; SaveClip(); }
    ImGui::SameLine();
    if (ImGui::Checkbox("Loop", &m_clip->loop)) SaveClip();
    ImGui::SameLine();
    if (ImGui::Button("+ Add Property")) ImGui::OpenPopup("AddProperty");
    ImGui::SameLine();
    if (ImGui::Button("Key All")) {                  // a key for every track, at the current time, from the current pose
        for (AnimTrack& t : m_clip->tracks) { float v[4]; if (AnimProperty::Get(AnimProperty::Resolve(target, t.path), t.property, v)) t.SetKey(Snap(m_time), v); }
        SaveClip();
    }
    if (m_previewing) { ImGui::SameLine(); if (ImGui::Button("Stop Preview")) StopPreview(app); }
    ImGui::EndDisabled();

    // ---- Add Property popup: everything animatable under the brick ----
    if (ImGui::BeginPopup("AddProperty")) {
        ImGui::SetNextItemWidth(260);
        ImGui::InputTextWithHint("##pf", "Search...", m_propFilter, sizeof(m_propFilter));
        std::string filter = m_propFilter;
        std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
        ImGui::BeginChild("##props", ImVec2(380, 320));
        std::vector<Brick*> tree; CollectTree(target, tree);
        for (Brick* b : tree) {
            std::string path = AnimProperty::PathOf(target, b);
            std::string label = path.empty() ? b->name + " (this brick)" : path;
            if (!ImGui::TreeNodeEx(label.c_str(), b == target ? ImGuiTreeNodeFlags_DefaultOpen : 0)) continue;
            std::string lastGroup;
            for (auto& p : AnimProperty::List(b)) {
                std::string low = p.property; std::transform(low.begin(), low.end(), low.begin(), ::tolower);
                if (!filter.empty() && low.find(filter) == std::string::npos) continue;
                bool exists = m_clip->Find(path, p.property) != nullptr;
                if (ImGui::Selectable(p.property.c_str(), exists, exists ? ImGuiSelectableFlags_Disabled : 0)) {
                    m_clip->GetOrAdd(path, p.property, p.components, p.stepped).SetKey(Snap(m_time), p.value);
                    SaveClip();
                }
            }
            ImGui::TreePop();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }

    // ---- playing / applying ----
    if (!playMode) {
        if (m_playing) {
            m_time += ImGui::GetIO().DeltaTime;
            if (m_time > m_clip->length) m_time = m_clip->loop ? std::fmod(m_time, std::max(0.01f, m_clip->length)) : m_clip->length;
            m_timeChanged = true;
        }
        if (m_timeChanged && m_previewing) {
            m_clip->Apply(target, m_time);
            m_recordBaseline = Snapshot(target);
            m_timeChanged = false;
        } else if (m_recording && m_previewing) {
            // what did you change since last frame? -> keys
            std::string now = Snapshot(target);
            if (now != m_recordBaseline && !m_recordBaseline.empty()) {
                Json a = Json::parse(m_recordBaseline), b = Json::parse(now);
                bool any = false;
                for (auto it = b.begin(); it != b.end(); ++it) {
                    auto old = a.find(it.key());
                    if (old != a.end() && (*old)["v"] == (*it)["v"]) continue;
                    if (old == a.end()) continue;                     // a new component appeared: not a change of a value
                    std::string key = it.key();
                    size_t bar = key.find('|');
                    std::string path = key.substr(0, bar), prop = key.substr(bar + 1);
                    {
                        float v[4] = { 0, 0, 0, 0 }, ov[4] = { 0, 0, 0, 0 };
                        int c = (*it)["c"].get<int>();
                        for (int i = 0; i < c; ++i) { v[i] = (*it)["v"][i].get<float>(); ov[i] = (*old)["v"][i].get<float>(); }
                        bool isNew = m_clip->Find(path, prop) == nullptr;
                        AnimTrack& t = m_clip->GetOrAdd(path, prop, c, (*it)["s"].get<bool>());
                        if (isNew && Snap(m_time) > 0.0f) t.SetKey(0.0f, ov);     // start from where it was
                        t.SetKey(Snap(m_time), v);
                        any = true;
                    }
                }
                if (any) SaveClip();
            }
            m_recordBaseline = now;
        }
    }

    // ---- tracks (left) + timeline (right) ----
    ImGui::Separator();
    const float rowH = ImGui::GetFrameHeight(), rulerH = 22.0f, nameW = 260.0f;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImGui::BeginChild("##tracks", ImVec2(0, avail.y), ImGuiChildFlags_None);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    float tlX = origin.x + nameW, tlW = std::max(50.0f, width - nameW);
    auto timeToX = [&](float t) { return tlX + 8.0f + (t - m_scroll) * m_zoom; };
    auto xToTime = [&](float x) { return std::max(0.0f, (x - tlX - 8.0f) / m_zoom + m_scroll); };

    // ruler
    ImVec2 rMin(tlX, origin.y), rMax(tlX + tlW, origin.y + rulerH);
    dl->AddRectFilled(rMin, rMax, IM_COL32(40, 42, 48, 255));
    float step = m_zoom > 300 ? 0.1f : m_zoom > 120 ? 0.25f : m_zoom > 50 ? 0.5f : 1.0f;
    for (float t = std::floor(m_scroll / step) * step; timeToX(t) < rMax.x; t += step) {
        float x = timeToX(t);
        if (x < tlX) continue;
        bool major = std::fabs(std::fmod(t + 1e-4f, 1.0f)) < 2e-3f;
        dl->AddLine(ImVec2(x, rMax.y - (major ? 10 : 5)), ImVec2(x, rMax.y), IM_COL32(150, 150, 150, 255));
        if (major || step >= 0.5f) { char buf[16]; snprintf(buf, sizeof(buf), "%.2g", t); dl->AddText(ImVec2(x + 2, rMin.y + 2), IM_COL32(170, 170, 170, 255), buf); }
    }
    float endX = timeToX(m_clip->length);
    dl->AddRectFilled(ImVec2(std::max(endX, tlX), rMin.y), rMax, IM_COL32(25, 25, 28, 200));   // past the end
    ImGui::SetCursorScreenPos(rMin);
    ImGui::InvisibleButton("##ruler", ImVec2(tlW, rulerH));
    if (!playMode && ImGui::IsItemActive()) { m_time = std::min(m_clip->length, Snap(xToTime(ImGui::GetIO().MousePos.x))); m_timeChanged = true; m_playing = false; StartPreview(app, target); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click / drag to scrub. Mouse wheel over the keys: zoom (Shift: scroll)");

    // rows
    int deleteTrack = -1;
    for (int ti = 0; ti < (int)m_clip->tracks.size(); ++ti) {
        AnimTrack& t = m_clip->tracks[(size_t)ti];
        float y = origin.y + rulerH + ti * rowH;
        ImU32 bg = ti % 2 ? IM_COL32(36, 37, 41, 255) : IM_COL32(32, 33, 37, 255);
        dl->AddRectFilled(ImVec2(origin.x, y), ImVec2(tlX + tlW, y + rowH), bg);
        bool missing = AnimProperty::Resolve(target, t.path) == nullptr;
        ImGui::SetCursorScreenPos(ImVec2(origin.x + 4, y + 2));
        ImGui::PushID(ti);
        if (ImGui::SmallButton("x")) deleteTrack = ti;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delete this track");
        ImGui::SameLine();
        ImGui::TextColored(missing ? ImVec4(1, 0.5f, 0.4f, 1) : ImVec4(0.85f, 0.85f, 0.85f, 1), "%s", t.Label().c_str());
        if (ImGui::IsItemHovered() && missing) ImGui::SetTooltip("No brick at '%s' under %s", t.path.c_str(), target->name.c_str());
        // row area: double-click = key here
        ImGui::SetCursorScreenPos(ImVec2(tlX, y));
        ImGui::InvisibleButton("##row", ImVec2(tlW, rowH));
        if (!playMode && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            float v[4];
            if (AnimProperty::Get(AnimProperty::Resolve(target, t.path), t.property, v)) { t.SetKey(Snap(xToTime(ImGui::GetIO().MousePos.x)), v); SaveClip(); }
        }
        // keys
        for (int ki = 0; ki < (int)t.keys.size(); ++ki) {
            float x = timeToX(t.keys[(size_t)ki].time), cy = y + rowH * 0.5f, s = rowH * 0.32f;
            if (x < tlX - s || x > tlX + tlW + s) continue;
            bool isSel = ti == m_selTrack && ki == m_selKey;
            ImVec2 d[4] = { ImVec2(x, cy - s), ImVec2(x + s, cy), ImVec2(x, cy + s), ImVec2(x - s, cy) };
            dl->AddConvexPolyFilled(d, 4, isSel ? IM_COL32(255, 210, 80, 255) : (t.stepped ? IM_COL32(120, 200, 255, 255) : IM_COL32(220, 220, 220, 255)));
            ImGui::SetCursorScreenPos(ImVec2(x - s, cy - s));
            ImGui::PushID(ki);
            ImGui::InvisibleButton("##key", ImVec2(s * 2, s * 2));
            if (!playMode && ImGui::IsItemClicked()) { m_selTrack = ti; m_selKey = ki; m_draggingKey = true; }
            if (ImGui::IsItemHovered()) {
                std::string vals; for (int c = 0; c < t.components; ++c) { char b[24]; snprintf(b, sizeof(b), c ? ", %.3g" : "%.3g", t.keys[(size_t)ki].v[c]); vals += b; }
                ImGui::SetTooltip("%.2f s: %s\nDrag to move, right-click to delete", t.keys[(size_t)ki].time, vals.c_str());
            }
            if (!playMode && ImGui::BeginPopupContextItem("##keyctx")) {
                if (ImGui::MenuItem("Delete Key")) { t.keys.erase(t.keys.begin() + ki); m_selKey = -1; SaveClip(); ImGui::EndPopup(); ImGui::PopID(); break; }
                if (ImGui::MenuItem("Jump Here")) { m_time = t.keys[(size_t)ki].time; m_timeChanged = true; StartPreview(app, target); }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    // drag the selected key in time
    if (m_draggingKey) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && m_selTrack >= 0 && m_selTrack < (int)m_clip->tracks.size()) {
            AnimTrack& t = m_clip->tracks[(size_t)m_selTrack];
            if (m_selKey >= 0 && m_selKey < (int)t.keys.size()) t.keys[(size_t)m_selKey].time = std::min(m_clip->length, Snap(xToTime(ImGui::GetIO().MousePos.x)));
        } else {
            m_draggingKey = false;
            if (m_selTrack >= 0 && m_selTrack < (int)m_clip->tracks.size()) {
                auto& keys = m_clip->tracks[(size_t)m_selTrack].keys;
                std::stable_sort(keys.begin(), keys.end(), [](const AnimKey& a, const AnimKey& b) { return a.time < b.time; });
            }
            SaveClip();
        }
    }
    if (!playMode && m_selKey >= 0 && ImGui::IsWindowFocused() && ImGui::IsKeyPressed(ImGuiKey_Delete) &&
        m_selTrack < (int)m_clip->tracks.size() && m_selKey < (int)m_clip->tracks[(size_t)m_selTrack].keys.size()) {
        auto& keys = m_clip->tracks[(size_t)m_selTrack].keys;
        keys.erase(keys.begin() + m_selKey);
        m_selKey = -1;
        SaveClip();
    }
    if (deleteTrack >= 0) { m_clip->tracks.erase(m_clip->tracks.begin() + deleteTrack); m_selTrack = m_selKey = -1; SaveClip(); }

    // time cursor
    float cx = timeToX(m_time);
    float bottom = origin.y + rulerH + std::max<int>(1, (int)m_clip->tracks.size()) * rowH;
    if (cx >= tlX) dl->AddLine(ImVec2(cx, origin.y), ImVec2(cx, bottom), m_recording ? IM_COL32(255, 70, 70, 255) : IM_COL32(255, 120, 60, 255), 2.0f);
    if (m_clip->tracks.empty()) {
        ImGui::SetCursorScreenPos(ImVec2(origin.x + 8, origin.y + rulerH + 8));
        ImGui::TextDisabled("No tracks yet. Press Record and move / change things, or use '+ Add Property'.");
    }
    // zoom / scroll with the wheel over the timeline
    ImVec2 m = ImGui::GetIO().MousePos;
    if (ImGui::IsWindowHovered() && m.x > tlX && ImGui::GetIO().MouseWheel != 0.0f) {
        if (ImGui::GetIO().KeyShift) m_scroll = std::max(0.0f, m_scroll - ImGui::GetIO().MouseWheel * 40.0f / m_zoom);
        else m_zoom = std::clamp(m_zoom * (ImGui::GetIO().MouseWheel > 0 ? 1.15f : 1.0f / 1.15f), 20.0f, 2000.0f);
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, bottom + 4));
    ImGui::Dummy(ImVec2(1, 1));
    ImGui::EndChild();
}

// =============================== Controller page =================================
static const char* kParamTypes[] = { "Float", "Int", "Bool", "Trigger" };
static const char* kOps[] = { ">", "<", "==", "!=", "is true", "is false" };

// Point on the edge of a state box, towards another point
static ImVec2 EdgePoint(ImVec2 c, ImVec2 toward, ImVec2 half)
{
    ImVec2 d(toward.x - c.x, toward.y - c.y);
    float sx = d.x != 0 ? half.x / std::fabs(d.x) : 1e9f, sy = d.y != 0 ? half.y / std::fabs(d.y) : 1e9f;
    float s = std::min(sx, sy);
    return ImVec2(c.x + d.x * std::min(s, 1.0f), c.y + d.y * std::min(s, 1.0f));
}

static float DistanceToSegment(ImVec2 p, ImVec2 a, ImVec2 b)
{
    ImVec2 ab(b.x - a.x, b.y - a.y), ap(p.x - a.x, p.y - a.y);
    float t = std::clamp((ap.x * ab.x + ap.y * ab.y) / std::max(1e-4f, ab.x * ab.x + ab.y * ab.y), 0.0f, 1.0f);
    float dx = a.x + ab.x * t - p.x, dy = a.y + ab.y * t - p.y;
    return std::sqrt(dx * dx + dy * dy);
}

void AnimationPanel::DrawControllerPage(EditorApp& app, Brick* target)
{
    bool playMode = app.IsPlaying();
    // the live Animator (while playing)
    AnimatorRuntime* live = nullptr;
    if (target)
        for (auto& c : target->GetComponents())
            if (auto* src = dynamic_cast<IAnimatorRuntimeSource*>(c.get())) if (src->ControllerPath() == m_ctrlPath) live = src->GetAnimatorRuntime();
    if (!playMode) live = nullptr;

    // ---- which controller ----
    ImGui::SetNextItemWidth(280);
    if (ImGui::BeginCombo("##ctrl", m_ctrlPath.empty() ? "(pick a controller)" : m_ctrlPath.c_str())) {
        for (auto& f : FilesWithExtension(".controller"))
            if (ImGui::Selectable(f.c_str(), f == m_ctrlPath)) { m_ctrlPath = f; m_ctrl = std::make_shared<AnimatorController>(); m_ctrl->Load(f); m_selState = m_selTransition = -1; }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New Controller")) {
        std::string path = UniquePath("Assets/Animations", SafeName(target ? target->name + "Controller" : std::string("Controller")), ".controller");
        m_ctrl = std::make_shared<AnimatorController>();
        AnimState idle; idle.name = "Idle"; idle.position = vec2(60, 60);
        if (!m_clipPath.empty()) idle.animation = m_clipPath;
        m_ctrl->states.push_back(idle);
        m_ctrl->defaultState = "Idle";
        m_ctrlPath = path;
        SaveController();
        Log::Info("Created %s", path.c_str());
    }
    if (target && m_ctrl && ComponentRegistry::Find("Animator")) {
        Component* anim = FindComp(target, "Animator");
        bool uses = anim && ReadStringField(anim, "Controller") == m_ctrlPath;
        if (!uses) {
            ImGui::SameLine();
            if (ImGui::Button(("Use on '" + target->name + "'").c_str()) && !playMode) {
                app.RecordUndo();
                if (!anim) anim = target->AddComponent("Animator");
                if (anim) WriteFields(anim, Json{ {"Controller", m_ctrlPath} });
                app.MarkDirty();
            }
        }
    }
    if (!m_ctrl) { ImGui::TextDisabled("Pick an animation controller (.controller) or make a new one."); return; }
    AnimatorController& C = *m_ctrl;
    bool changed = false;

    float leftW = 262.0f, rightW = 280.0f;
    ImVec2 avail = ImGui::GetContentRegionAvail();

    // ---- parameters (left) ----
    ImGui::BeginChild("##params", ImVec2(leftW, avail.y), ImGuiChildFlags_Borders);
    ImGui::SeparatorText(live ? "Parameters (live)" : "Parameters");
    int removeParam = -1;
    for (int i = 0; i < (int)C.parameters.size(); ++i) {
        AnimParameter& p = C.parameters[(size_t)i];
        ImGui::PushID(i);
        ImGui::SetNextItemWidth(78);
        std::string oldName = p.name;
        if (ImGui::InputText("##n", &p.name)) {
            for (auto& t : C.transitions) for (auto& c : t.conditions) if (c.parameter == oldName) c.parameter = p.name;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        ImGui::SameLine(); ImGui::SetNextItemWidth(74);
        if (ImGui::Combo("##t", &p.type, kParamTypes, 4)) changed = true;
        ImGui::SameLine(); ImGui::SetNextItemWidth(44);
        if (live) {                                        // change it while playing (for testing)
            float v = live->GetFloat(p.name);
            if (p.type == AnimParameter::Trigger) { if (ImGui::SmallButton("Fire")) live->SetTrigger(p.name); }
            else if (p.type == AnimParameter::Bool) { bool b = v > 0.5f; if (ImGui::Checkbox("##lv", &b)) live->SetBool(p.name, b); }
            else if (ImGui::DragFloat("##lv", &v, 0.05f)) live->SetFloat(p.name, v);
        } else if (p.type == AnimParameter::Bool) {
            bool b = p.defaultValue > 0.5f; if (ImGui::Checkbox("##d", &b)) { p.defaultValue = b ? 1.0f : 0.0f; changed = true; }
        } else if (p.type != AnimParameter::Trigger) {
            ImGui::DragFloat("##d", &p.defaultValue, 0.05f); if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        } else ImGui::Dummy(ImVec2(44, 1));
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) removeParam = i;
        ImGui::PopID();
    }
    if (removeParam >= 0) { C.parameters.erase(C.parameters.begin() + removeParam); changed = true; }
    ImGui::TextDisabled("Add:");
    for (int ty = 0; ty < 4; ++ty) {
        ImGui::SameLine();
        if (ImGui::SmallButton(kParamTypes[ty])) {
            AnimParameter p; p.type = ty; p.name = std::string(kParamTypes[ty]) + std::to_string(C.parameters.size() + 1);
            C.parameters.push_back(p); changed = true;
        }
    }
    ImGui::Spacing();
    ImGui::TextWrapped("Scripts: Animators::SetFloat(b, \"Speed\", 2) / SetTrigger(b, \"Jump\"). Lua: Animators.SetTrigger(brick, \"Jump\")");
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- graph (middle) ----
    float graphW = std::max(100.0f, avail.x - leftW - rightW - 16.0f);
    ImGui::BeginChild("##graph", ImVec2(graphW, avail.y), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), IM_COL32(28, 29, 33, 255));
    for (float gx = std::fmod(m_panX, 32.0f); gx < size.x; gx += 32.0f) dl->AddLine(ImVec2(o.x + gx, o.y), ImVec2(o.x + gx, o.y + size.y), IM_COL32(40, 41, 46, 255));
    for (float gy = std::fmod(m_panY, 32.0f); gy < size.y; gy += 32.0f) dl->AddLine(ImVec2(o.x, o.y + gy), ImVec2(o.x + size.x, o.y + gy), IM_COL32(40, 41, 46, 255));
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    bool canvasHovered = ImGui::IsItemHovered();
    ImVec2 mouse = ImGui::GetIO().MousePos;
    if (canvasHovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) { m_panX += ImGui::GetIO().MouseDelta.x; m_panY += ImGui::GetIO().MouseDelta.y; }

    const ImVec2 half(70, 18);
    auto stateCenter = [&](int i) -> ImVec2 {
        if (i == -2) return ImVec2(o.x + m_panX + 10 + half.x, o.y + m_panY - 30 + half.y);   // Any State
        const AnimState& s = C.states[(size_t)i];
        return ImVec2(o.x + m_panX + s.position.x + half.x, o.y + m_panY + s.position.y + half.y);
    };
    auto indexOf = [&](const std::string& name) -> int {
        if (name == AnimatorController::AnyState) return -2;
        for (int i = 0; i < (int)C.states.size(); ++i) if (C.states[(size_t)i].name == name) return i;
        return -1;
    };
    auto stateAt = [&](ImVec2 p) -> int {
        for (int i = (int)C.states.size() - 1; i >= -2; --i) {
            if (i == -1) continue;
            ImVec2 c = stateCenter(i);
            if (std::fabs(p.x - c.x) <= half.x && std::fabs(p.y - c.y) <= half.y) return i;
        }
        return -1;
    };

    // transitions (arrows)
    int hoveredTransition = -1;
    for (int i = 0; i < (int)C.transitions.size(); ++i) {
        const AnimTransition& t = C.transitions[(size_t)i];
        int a = indexOf(t.from), b = indexOf(t.to);
        if (a == -1 || b < 0) continue;
        ImVec2 ca = stateCenter(a), cb = stateCenter(b);
        ImVec2 dir(cb.x - ca.x, cb.y - ca.y);
        float len = std::max(1.0f, std::sqrt(dir.x * dir.x + dir.y * dir.y));
        ImVec2 nrm(-dir.y / len * 7.0f, dir.x / len * 7.0f);                        // A->B and B->A side by side
        ImVec2 p0 = EdgePoint(ca, cb, half), p1 = EdgePoint(cb, ca, half);
        p0.x += nrm.x; p0.y += nrm.y; p1.x += nrm.x; p1.y += nrm.y;
        bool sel = i == m_selTransition;
        bool live2 = live && live->CurrentState() == t.from && live->NextState() == t.to;
        if (canvasHovered && DistanceToSegment(mouse, p0, p1) < 6.0f) hoveredTransition = i;
        ImU32 col = sel ? IM_COL32(255, 210, 80, 255) : live2 ? IM_COL32(90, 220, 120, 255) : (i == hoveredTransition ? IM_COL32(230, 230, 230, 255) : IM_COL32(170, 170, 175, 255));
        if (t.conditions.empty() && !t.hasExitTime) col = IM_COL32(230, 90, 80, 255);    // never fires: show it
        dl->AddLine(p0, p1, col, sel ? 3.0f : 2.0f);
        ImVec2 mid((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f), u(dir.x / len, dir.y / len);
        dl->AddTriangleFilled(ImVec2(mid.x + u.x * 8, mid.y + u.y * 8), ImVec2(mid.x - u.x * 5 + u.y * 6, mid.y - u.y * 5 - u.x * 6),
                              ImVec2(mid.x - u.x * 5 - u.y * 6, mid.y - u.y * 5 + u.x * 6), col);
    }
    // states (boxes)
    for (int i = -2; i < (int)C.states.size(); ++i) {
        if (i == -1) continue;
        ImVec2 c = stateCenter(i), mn(c.x - half.x, c.y - half.y), mx(c.x + half.x, c.y + half.y);
        bool isAny = i == -2;
        const std::string& name = isAny ? std::string(AnimatorController::AnyState) : C.states[(size_t)i].name;
        bool isDefault = !isAny && name == C.defaultState;
        bool isLive = live && live->CurrentState() == name;
        ImU32 fill = isAny ? IM_COL32(60, 80, 110, 255) : isLive ? IM_COL32(50, 120, 70, 255) : isDefault ? IM_COL32(150, 90, 30, 255) : IM_COL32(64, 66, 74, 255);
        dl->AddRectFilled(mn, mx, fill, 6.0f);
        dl->AddRect(mn, mx, i == m_selState ? IM_COL32(255, 210, 80, 255) : IM_COL32(20, 20, 22, 255), 6.0f, 0, i == m_selState ? 2.5f : 1.0f);
        ImVec2 ts = ImGui::CalcTextSize(name.c_str());
        dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), IM_COL32(240, 240, 240, 255), name.c_str());
        if (isLive) {                                       // how far it has played
            float f = std::fmod(live->NormalizedTime(), 1.0f);
            dl->AddRectFilled(ImVec2(mn.x + 4, mx.y - 5), ImVec2(mn.x + 4 + (mx.x - mn.x - 8) * f, mx.y - 2), IM_COL32(140, 240, 160, 255));
        }
    }
    if (m_linking && m_linkFrom != -1) {
        dl->AddLine(stateCenter(m_linkFrom), mouse, IM_COL32(255, 210, 80, 255), 2.0f);
        dl->AddText(ImVec2(o.x + 8, o.y + size.y - 22), IM_COL32(255, 210, 80, 255), "Click the state it goes to (Esc / right-click cancels)");
        if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) m_linking = false;
    }

    // mouse
    if (canvasHovered && !playMode) {
        int hit = stateAt(mouse);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            if (m_linking) {
                if (hit >= 0 && hit != m_linkFrom) {
                    AnimTransition t;
                    t.from = m_linkFrom == -2 ? std::string(AnimatorController::AnyState) : C.states[(size_t)m_linkFrom].name;
                    t.to = C.states[(size_t)hit].name;
                    C.transitions.push_back(t);
                    m_selTransition = (int)C.transitions.size() - 1; m_selState = -1;
                    changed = true;
                }
                m_linking = false;
            } else if (hit != -1) { m_selState = hit; m_selTransition = -1; m_dragState = hit >= 0 ? hit : -1; }
            else if (hoveredTransition >= 0) { m_selTransition = hoveredTransition; m_selState = -1; }
            else { m_selState = m_selTransition = -1; }
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !m_linking) {
            if (hit != -1) { m_selState = hit; ImGui::OpenPopup("StateMenu"); }
            else ImGui::OpenPopup("CanvasMenu");
        }
    }
    if (m_dragState >= 0) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && m_dragState < (int)C.states.size()) {
            C.states[(size_t)m_dragState].position.x += ImGui::GetIO().MouseDelta.x;
            C.states[(size_t)m_dragState].position.y += ImGui::GetIO().MouseDelta.y;
        } else { m_dragState = -1; changed = true; }
    }
    static ImVec2 s_menuPos;
    if (ImGui::IsPopupOpen("CanvasMenu") == false && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) s_menuPos = mouse;
    if (ImGui::BeginPopup("CanvasMenu")) {
        if (ImGui::MenuItem("New State")) {
            AnimState s;
            s.name = "State " + std::to_string(C.states.size() + 1);
            s.position = vec2(s_menuPos.x - o.x - m_panX - half.x, s_menuPos.y - o.y - m_panY - half.y);
            if (C.states.empty()) C.defaultState = s.name;
            C.states.push_back(s);
            m_selState = (int)C.states.size() - 1; m_selTransition = -1;
            changed = true;
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("StateMenu")) {
        bool isAny = m_selState == -2;
        if (ImGui::MenuItem("Make Transition")) { m_linking = true; m_linkFrom = m_selState; }
        if (!isAny && m_selState >= 0 && ImGui::MenuItem("Set as Default State")) { C.defaultState = C.states[(size_t)m_selState].name; changed = true; }
        if (!isAny && m_selState >= 0 && ImGui::MenuItem("Delete State")) {
            std::string n = C.states[(size_t)m_selState].name;
            C.states.erase(C.states.begin() + m_selState);
            C.transitions.erase(std::remove_if(C.transitions.begin(), C.transitions.end(), [&](const AnimTransition& t) { return t.from == n || t.to == n; }), C.transitions.end());
            if (C.defaultState == n) C.defaultState = C.states.empty() ? "" : C.states[0].name;
            m_selState = -1; changed = true;
        }
        ImGui::EndPopup();
    }
    if (C.states.empty()) ImGui::SetCursorScreenPos(ImVec2(o.x + 12, o.y + size.y * 0.5f)), ImGui::TextDisabled("Right-click to add a state. Middle-drag to pan.");
    ImGui::EndChild();
    ImGui::SameLine();

    // ---- details (right) ----
    ImGui::BeginChild("##details", ImVec2(rightW, avail.y), ImGuiChildFlags_Borders);
    ImGui::BeginDisabled(playMode);
    if (m_selState >= 0 && m_selState < (int)C.states.size()) {
        AnimState& s = C.states[(size_t)m_selState];
        ImGui::SeparatorText("State");
        std::string old = s.name;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##sname", &s.name)) {
            for (auto& t : C.transitions) { if (t.from == old) t.from = s.name; if (t.to == old) t.to = s.name; }
            if (C.defaultState == old) C.defaultState = s.name;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        ImGui::Text("Animation");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##sanim", s.animation.empty() ? "(none)" : s.animation.c_str())) {
            if (ImGui::Selectable("(none)", s.animation.empty())) { s.animation.clear(); changed = true; }
            for (auto& f : FilesWithExtension(".anim")) if (ImGui::Selectable(f.c_str(), f == s.animation)) { s.animation = f; changed = true; }
            ImGui::EndCombo();
        }
        if (ImGui::DragFloat("Speed", &s.speed, 0.01f, 0.0f, 10.0f)) {}
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        if (s.name != C.defaultState && ImGui::Button("Set as Default State")) { C.defaultState = s.name; changed = true; }
        if (!s.animation.empty() && ImGui::Button("Edit this Animation")) { OpenClip(s.animation); }
        if (ImGui::Button("Make Transition from here")) { m_linking = true; m_linkFrom = m_selState; }
    } else if (m_selState == -2) {
        ImGui::SeparatorText("Any State");
        ImGui::TextWrapped("Transitions from Any State can happen whatever is playing (e.g. 'Hit' or 'Die').");
        if (ImGui::Button("Make Transition from Any State")) { m_linking = true; m_linkFrom = -2; }
    } else if (m_selTransition >= 0 && m_selTransition < (int)C.transitions.size()) {
        AnimTransition& t = C.transitions[(size_t)m_selTransition];
        ImGui::SeparatorText("Transition");
        ImGui::TextWrapped("%s  ->  %s", t.from.c_str(), t.to.c_str());
        if (ImGui::DragFloat("Fade (s)", &t.duration, 0.01f, 0.0f, 5.0f)) {}
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
        if (ImGui::Checkbox("Has Exit Time", &t.hasExitTime)) changed = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Wait until the animation has played this much (1 = to the end)");
        if (t.hasExitTime) { ImGui::DragFloat("Exit Time", &t.exitTime, 0.01f, 0.0f, 10.0f); if (ImGui::IsItemDeactivatedAfterEdit()) changed = true; }
        ImGui::SeparatorText("Conditions (all must be true)");
        int removeCond = -1;
        for (int i = 0; i < (int)t.conditions.size(); ++i) {
            AnimCondition& c = t.conditions[(size_t)i];
            ImGui::PushID(i);
            ImGui::SetNextItemWidth(90);
            if (ImGui::BeginCombo("##p", c.parameter.empty() ? "?" : c.parameter.c_str())) {
                for (auto& p : C.parameters) if (ImGui::Selectable(p.name.c_str(), p.name == c.parameter)) {
                    c.parameter = p.name;
                    if (p.type == AnimParameter::Bool || p.type == AnimParameter::Trigger) c.op = AnimCondition::IsTrue;
                    changed = true;
                }
                ImGui::EndCombo();
            }
            const AnimParameter* p = C.FindParameter(c.parameter);
            int type = p ? p->type : AnimParameter::Float;
            ImGui::SameLine();
            if (type == AnimParameter::Trigger) { ImGui::TextDisabled("is fired"); c.op = AnimCondition::IsTrue; }
            else if (type == AnimParameter::Bool) {
                int b = c.op == AnimCondition::IsFalse ? 1 : 0;
                ImGui::SetNextItemWidth(80);
                if (ImGui::Combo("##o", &b, "is true\0is false\0")) { c.op = b ? AnimCondition::IsFalse : AnimCondition::IsTrue; changed = true; }
            } else {
                int op = std::min(c.op, 3);
                ImGui::SetNextItemWidth(46);
                if (ImGui::Combo("##o", &op, kOps, 4)) { c.op = op; changed = true; }
                ImGui::SameLine(); ImGui::SetNextItemWidth(56);
                ImGui::DragFloat("##v", &c.value, 0.05f);
                if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("x")) removeCond = i;
            ImGui::PopID();
        }
        if (removeCond >= 0) { t.conditions.erase(t.conditions.begin() + removeCond); changed = true; }
        if (ImGui::Button("+ Condition")) {
            AnimCondition c;
            if (!C.parameters.empty()) { c.parameter = C.parameters[0].name; if (C.parameters[0].type >= AnimParameter::Bool) c.op = AnimCondition::IsTrue; }
            t.conditions.push_back(c); changed = true;
        }
        if (t.conditions.empty() && !t.hasExitTime) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "Add a condition or an Exit Time,\notherwise it never happens.");
        ImGui::Spacing();
        if (ImGui::Button("Delete Transition")) { C.transitions.erase(C.transitions.begin() + m_selTransition); m_selTransition = -1; changed = true; }
    } else {
        ImGui::TextWrapped("Click a state or an arrow to edit it.\n\nRight-click the graph: New State.\nRight-click a state: Make Transition, Set as Default.\nOrange = default state, green = playing now.");
    }
    ImGui::EndDisabled();
    ImGui::EndChild();

    if (changed && !playMode) SaveController();
}

} // namespace BE
