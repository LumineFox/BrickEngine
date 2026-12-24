#include "InspectorReflector.h"
#include "Scene/Scene.h"
#include "Graphics/Assets.h"
#include "Graphics/Texture.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <filesystem>
#include <algorithm>
#include <cstring>

namespace fs = std::filesystem;

namespace BE {

InspectorReflector::InspectorReflector(Scene* scene, std::function<void()> onBeginEdit)
    : m_scene(scene), m_onBeginEdit(std::move(onBeginEdit)) {}

InspectorReflector::~InspectorReflector() { if (m_inTable) End(); }

void InspectorReflector::Begin(const char* tableId)
{
    m_inTable = ImGui::BeginTable(tableId, 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_NoSavedSettings);
    if (m_inTable) {
        ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthStretch, 0.38f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.62f);
    }
}

void InspectorReflector::End()
{
    if (m_inTable) ImGui::EndTable();
    m_inTable = false;
}

bool InspectorReflector::Row(const char* label, const FieldOptions& o)
{
    if (!m_inTable) return false;
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (o.tooltip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", o.tooltip);
    ImGui::TableSetColumnIndex(1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (o.readOnly) ImGui::BeginDisabled();
    return true;
}

void InspectorReflector::AfterWidget(bool edited)
{
    if (ImGui::IsItemActivated() && m_onBeginEdit) m_onBeginEdit();   // drag/typing starts -> Undo point
    if (edited) changed = true;
}

#define BE_ROW(label, o) if (!Row(label, o)) return; ImGui::PushID(label);
#define BE_END(o) ImGui::PopID(); if (o.readOnly) ImGui::EndDisabled();

void InspectorReflector::Field(const char* n, bool& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    AfterWidget(ImGui::Checkbox("##v", &v));
    BE_END(o);
}

void InspectorReflector::Field(const char* n, int& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    bool e = (o.min < o.max) ? ImGui::SliderInt("##v", &v, (int)o.min, (int)o.max)
                             : ImGui::DragInt("##v", &v, 0.2f);
    AfterWidget(e);
    BE_END(o);
}

void InspectorReflector::Field(const char* n, float& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    bool e = (o.min < o.max) ? ImGui::SliderFloat("##v", &v, o.min, o.max)
                             : ImGui::DragFloat("##v", &v, o.speed, 0.0f, 0.0f, "%.3f");
    AfterWidget(e);
    BE_END(o);
}

void InspectorReflector::Field(const char* n, std::string& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    AfterWidget(ImGui::InputText("##v", &v));
    BE_END(o);
}

void InspectorReflector::Field(const char* n, vec2& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    AfterWidget(ImGui::DragFloat2("##v", &v.x, o.speed));
    BE_END(o);
}

void InspectorReflector::Field(const char* n, vec3& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    if (o.color) { AfterWidget(ImGui::ColorEdit3("##v", &v.x)); }
    else {
        bool activated = false;
        bool e = DragVec3Colored("##v", v, o.speed, &activated);
        if (activated && m_onBeginEdit) m_onBeginEdit();
        if (e) changed = true;
    }
    BE_END(o);
}

void InspectorReflector::Field(const char* n, vec4& v, const FieldOptions& o)
{
    BE_ROW(n, o);
    bool e = o.color ? ImGui::ColorEdit4("##v", &v.x, ImGuiColorEditFlags_AlphaBar)
                     : ImGui::DragFloat4("##v", &v.x, o.speed);
    AfterWidget(e);
    BE_END(o);
}

void InspectorReflector::Enum(const char* n, int& v, std::initializer_list<const char*> options)
{
    FieldOptions o;
    BE_ROW(n, o);
    std::vector<const char*> items(options);
    const char* preview = (v >= 0 && v < (int)items.size()) ? items[(size_t)v] : "?";
    if (ImGui::BeginCombo("##v", preview)) {
        for (int i = 0; i < (int)items.size(); ++i) {
            if (ImGui::Selectable(items[(size_t)i], i == v) && i != v) {
                if (m_onBeginEdit) m_onBeginEdit();
                v = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    BE_END(o);
}

bool InspectorReflector::Module(const char* name, bool* enabled)
{
    bool hadTable = m_inTable;
    if (m_inTable) { ImGui::EndTable(); m_inTable = false; }
    ImGui::PushID(name);
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding;
    if (!enabled) flags |= ImGuiTreeNodeFlags_DefaultOpen;        // always-on sections (Main, Renderer) start open
    float x = ImGui::GetCursorPosX();
    bool open = ImGui::TreeNodeEx("##module", flags, "%s%s", enabled ? "      " : "", name);
    if (enabled) {
        ImGui::SameLine(x + ImGui::GetTreeNodeToLabelSpacing() - 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1, 1));
        bool before = *enabled;
        if (ImGui::Checkbox("##on", enabled)) {
            bool now = *enabled; *enabled = before;              // undo snapshot must see the old value
            if (m_onBeginEdit) m_onBeginEdit();
            *enabled = now;
            changed = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(*enabled ? "On - click to switch this feature off" : "Off - click to use this feature");
        ImGui::PopStyleVar();
    }
    ImGui::PopID();
    if (hadTable) Begin("##afterModule");
    if (!open) return false;
    ImGui::Indent(6.0f);
    bool off = enabled && !*enabled;
    m_moduleDisabled.push_back(off);
    if (off) ImGui::BeginDisabled();
    return true;
}

void InspectorReflector::EndModule()
{
    bool off = !m_moduleDisabled.empty() && m_moduleDisabled.back();
    if (!m_moduleDisabled.empty()) m_moduleDisabled.pop_back();
    if (off) ImGui::EndDisabled();
    bool hadTable = m_inTable;
    if (m_inTable) { ImGui::EndTable(); m_inTable = false; }
    ImGui::Unindent(6.0f);
    ImGui::TreePop();
    if (hadTable) Begin("##afterModuleEnd");
}

void InspectorReflector::EnumList(const char* n, int& v, const std::vector<std::string>& options)
{
    FieldOptions o;
    BE_ROW(n, o);
    const char* preview = (v >= 0 && v < (int)options.size()) ? options[(size_t)v].c_str() : "?";
    if (ImGui::BeginCombo("##v", preview)) {
        for (int i = 0; i < (int)options.size(); ++i) {
            if (ImGui::Selectable(options[(size_t)i].c_str(), i == v) && i != v) {
                if (m_onBeginEdit) m_onBeginEdit();
                v = i;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    BE_END(o);
}

static bool HasExtension(const std::string& path, const char* extensions)
{
    std::string ext = fs::path(path).extension().string();
    if (ext.empty()) return false;
    std::string list = std::string(";") + extensions + ";";
    return list.find(";" + ext + ";") != std::string::npos;
}

void InspectorReflector::Asset(const char* n, std::string& path, const char* extensions)
{
    FieldOptions o;
    BE_ROW(n, o);
    float buttonW = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(-buttonW - ImGui::GetStyle().ItemSpacing.x);
    AfterWidget(ImGui::InputText("##v", &path));

    // Drag a file from the Project window onto the field
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("ASSET_PATH")) {
            std::string dropped((const char*)p->Data);
            if (HasExtension(dropped, extensions)) {
                if (m_onBeginEdit) m_onBeginEdit();
                path = dropped;
                changed = true;
            }
        }
        ImGui::EndDragDropTarget();
    }
    ImGui::SameLine();
    if (ImGui::Button("...", ImVec2(buttonW, 0))) ImGui::OpenPopup("pick");
    if (ImGui::BeginPopup("pick")) {
        ImGui::TextDisabled("Pick %s", extensions);
        ImGui::Separator();
        std::error_code ec;
        std::vector<std::string> files;
        for (const char* root : { "Assets", "Shaders" })
            for (auto& e : fs::recursive_directory_iterator(root, ec))
                if (e.is_regular_file(ec) && HasExtension(e.path().string(), extensions) &&
                    e.path().generic_string().find("/Include/") == std::string::npos &&
                    e.path().generic_string().find("/PostProcessing/") == std::string::npos)   // skip shader include files
                    files.push_back(e.path().generic_string());
        std::sort(files.begin(), files.end());
        if (files.empty()) ImGui::TextDisabled("(no matching files in Assets/ or Shaders/)");
        for (auto& f : files)
            if (ImGui::Selectable(f.c_str(), f == path)) {
                if (m_onBeginEdit) m_onBeginEdit();
                path = f;
                changed = true;
            }
        ImGui::EndPopup();
    }
    BE_END(o);
}

void InspectorReflector::BrickRef(const char* n, uint64_t& id)
{
    FieldOptions o;
    BE_ROW(n, o);
    Brick* target = (m_scene && id) ? m_scene->Find(id) : nullptr;
    std::string label = target ? target->name : (id ? "(missing)" : "None (Brick)");
    if (ImGui::Button(label.c_str(), ImVec2(-FLT_MIN, 0))) ImGui::OpenPopup("pick");
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("BRICK")) {
            if (m_onBeginEdit) m_onBeginEdit();
            id = *(const uint64_t*)p->Data;
            changed = true;
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopup("pick")) {
        if (ImGui::Selectable("None", id == 0)) { if (m_onBeginEdit) m_onBeginEdit(); id = 0; changed = true; }
        if (m_scene)
            for (Brick* b : m_scene->AllBricks()) {
                ImGui::PushID((void*)b);
                if (ImGui::Selectable(b->name.c_str(), b->id == id)) { if (m_onBeginEdit) m_onBeginEdit(); id = b->id; changed = true; }
                ImGui::PopID();
            }
        ImGui::EndPopup();
    }
    BE_END(o);
}

void InspectorReflector::Properties(const char* n, std::map<std::string, vec4>& values,
                                    const std::vector<ShaderProperty>& props)
{
    Header(n);
    bool any = false;
    for (const ShaderProperty& p : props) if (p.type != ShaderProperty::Texture) any = true;
    if (!any) { Info("This shader has no editable values."); return; }
    for (const ShaderProperty& p : props) {
        if (p.type == ShaderProperty::Texture) continue;   // drawn by Textures()
        auto it = values.find(p.name);
        vec4 v = it != values.end() ? it->second : p.defaultValue;
        vec4 before = v;
        FieldOptions o;
        // show "u_Color" as "Color"
        std::string label = p.name.rfind("u_", 0) == 0 ? p.name.substr(2) : p.name;
        if (!Row(label.c_str(), o)) return;
        ImGui::PushID(p.name.c_str());
        bool e = false;
        switch (p.type) {
            case ShaderProperty::Float: e = ImGui::DragFloat("##v", &v.x, 0.01f); break;
            case ShaderProperty::Vec2:  e = ImGui::DragFloat2("##v", &v.x, 0.01f); break;
            case ShaderProperty::Vec3:  e = ImGui::DragFloat3("##v", &v.x, 0.01f); break;
            case ShaderProperty::Vec4:  e = ImGui::DragFloat4("##v", &v.x, 0.01f); break;
            case ShaderProperty::Color: e = ImGui::ColorEdit4("##v", &v.x, ImGuiColorEditFlags_AlphaBar); break;
            case ShaderProperty::Texture: break;
        }
        AfterWidget(e);
        if (e && v != before) values[p.name] = v;
        ImGui::PopID();
    }
}

// ---- Lists: a collapsible node, each element its own collapsible node ----
bool InspectorReflector::BeginList(const char* n, size_t& count)
{
    bool hadTable = m_inTable;
    if (hadTable) End();
    // the list starts open (one line per element); each element starts closed
    bool open = ImGui::TreeNodeEx(n, ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_DefaultOpen,
                                  "%s  (%zu)", n, count);
    if (!open) { if (hadTable) Begin(n); return false; }
    m_listHadTable.push_back(hadTable);
    return true;
}

bool InspectorReflector::BeginElement(size_t index, const char* label)
{
    ImGui::PushID((int)index);
    bool open = ImGui::TreeNodeEx("##element", ImGuiTreeNodeFlags_SpanAvailWidth, "%zu  %s", index, label ? label : "");
    if (!open) { ImGui::PopID(); return false; }
    Begin("##elementFields");
    return true;
}

void InspectorReflector::EndElement()
{
    End();
    ImGui::TreePop();
    ImGui::PopID();
}

void InspectorReflector::EndList()
{
    ImGui::TreePop();
    bool hadTable = m_listHadTable.empty() ? false : m_listHadTable.back();
    if (!m_listHadTable.empty()) m_listHadTable.pop_back();
    if (hadTable) Begin("##afterList");
}

bool InspectorReflector::Button(const char* label)
{
    bool hadTable = m_inTable;
    if (hadTable) End();
    bool clicked = ImGui::Button(label, ImVec2(-FLT_MIN, 0));
    if (clicked && m_onBeginEdit) m_onBeginEdit();   // undo point before the button's action
    if (clicked) changed = true;
    if (hadTable) Begin(label);
    return clicked;
}

// Texture slots: thumbnail + file name + "..." picker; drop an image from the Project window
void InspectorReflector::Textures(const char* n, std::map<std::string, std::string>& textures,
                                  const std::vector<ShaderProperty>& props)
{
    bool any = false;
    for (const ShaderProperty& p : props) if (p.type == ShaderProperty::Texture) any = true;
    if (!any) return;
    Header(n);
    const char* exts = Texture::ImageExtensions();
    for (const ShaderProperty& p : props) {
        if (p.type != ShaderProperty::Texture) continue;
        std::string label = p.name.rfind("u_", 0) == 0 ? p.name.substr(2) : p.name;
        FieldOptions o;
        if (!Row(label.c_str(), o)) return;
        ImGui::PushID(p.name.c_str());
        std::string& path = textures[p.name];
        float thumb = ImGui::GetFrameHeight() * 1.6f;
        unsigned int texId = path.empty() ? 0 : Assets::TextureId(path);   // images and live Stream Textures
        if (texId) ImGui::Image((ImTextureID)(intptr_t)texId, ImVec2(thumb, thumb), ImVec2(0, 1), ImVec2(1, 0));
        else       ImGui::Button("none", ImVec2(thumb, thumb));
        auto acceptDrop = [&]() {
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("ASSET_PATH")) {
                    std::string dropped((const char*)pl->Data);
                    if (Texture::IsImageFile(dropped) || Assets::IsStreamTexture(dropped)) { if (m_onBeginEdit) m_onBeginEdit(); path = dropped; changed = true; }
                }
                ImGui::EndDragDropTarget();
            }
        };
        acceptDrop();
        ImGui::SameLine();
        ImGui::BeginGroup();
        std::string shown = path.empty() ? std::string("(empty - drag an image or .stex here)") : fs::path(path).filename().string();
        ImGui::TextUnformatted(shown.c_str());
        if (ImGui::SmallButton("Pick...")) ImGui::OpenPopup("pickTex");
        if (!path.empty()) { ImGui::SameLine(); if (ImGui::SmallButton("Clear")) { if (m_onBeginEdit) m_onBeginEdit(); path.clear(); changed = true; } }
        ImGui::EndGroup();
        acceptDrop();
        if (ImGui::BeginPopup("pickTex")) {
            std::error_code ec;
            std::vector<std::string> files;
            for (const char* root : { "Assets", "Shaders" })
                for (auto& e : fs::recursive_directory_iterator(root, ec))
                    if (e.is_regular_file(ec) && (HasExtension(e.path().string(), exts) || Assets::IsStreamTexture(e.path().string())))
                        files.push_back(e.path().generic_string());
            std::sort(files.begin(), files.end());
            if (files.empty()) ImGui::TextDisabled("(no images in Assets/)");
            for (auto& f : files)
                if (ImGui::Selectable(f.c_str(), f == path)) { if (m_onBeginEdit) m_onBeginEdit(); path = f; changed = true; }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
}

void InspectorReflector::Header(const char* text)
{
    bool wasInTable = m_inTable;
    if (wasInTable) End();
    ImGui::SeparatorText(text);
    if (wasInTable) Begin(text);
}

void InspectorReflector::Info(const char* text)
{
    bool wasInTable = m_inTable;
    if (wasInTable) End();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
    if (wasInTable) Begin(text);
}

bool DragVec3Colored(const char* id, vec3& v, float speed, bool* activatedOut)
{
    // X / Y / Z boxes with red / green / blue labels, like Unity
    ImGui::PushID(id);
    bool changedAny = false;
    float full = ImGui::CalcItemWidth();
    float labelW = ImGui::CalcTextSize("X").x + 4.0f;
    float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    float w = (full - 3 * labelW - 2 * spacing) / 3.0f;
    const char* names[3] = { "X", "Y", "Z" };
    const ImVec4 colors[3] = { {0.90f, 0.35f, 0.35f, 1}, {0.45f, 0.85f, 0.35f, 1}, {0.35f, 0.55f, 0.95f, 1} };
    bool activated = false;
    for (int i = 0; i < 3; ++i) {
        if (i) ImGui::SameLine(0, spacing);
        ImGui::TextColored(colors[i], "%s", names[i]);
        ImGui::SameLine(0, 2.0f);
        ImGui::SetNextItemWidth(w);
        ImGui::PushID(i);
        changedAny |= ImGui::DragFloat("##c", &v[i], speed, 0.0f, 0.0f, "%.3f");
        activated |= ImGui::IsItemActivated();
        ImGui::PopID();
    }
    ImGui::PopID();
    if (activatedOut) *activatedOut = activated;
    return changedAny;
}

} // namespace BE
