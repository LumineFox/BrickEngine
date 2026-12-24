// Inspector window: name, Transform and every component of the selected brick.
#include <fstream>
#include "EditorApp.h"
#include "InspectorReflector.h"
#include "imgui.h"
#include "Core/Log.h"
#include "Core/JsonReflect.h"
#include "misc/cpp/imgui_stdlib.h"
#include <cstring>
#include <cstdio>
#include <cctype>
#include <map>
#include <filesystem>
namespace fs = std::filesystem;

namespace BE {

// The .lua file of a Lua Script component (it lives in Plugins/, so read its "Script" field generically)
static std::string LuaScriptPath(Component* c)
{
    if (std::string(c->TypeName()) != "LuaScript") return "";
    Json data;
    JsonWriter w(data);
    c->Reflect(w);
    return data.contains("Script") && data["Script"].is_string() ? data["Script"].get<std::string>() : "";
}

static std::string g_componentClipboard;   // "Copy Component" / "Paste Values"

static bool ContainsNoCase(const std::string& text, const char* filter)
{
    if (!filter[0]) return true;
    std::string a = text, b = filter;
    for (auto& c : a) c = (char)std::tolower((unsigned char)c);
    for (auto& c : b) c = (char)std::tolower((unsigned char)c);
    return a.find(b) != std::string::npos;
}

void InspectorPanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("Inspector", &app.showInspector)) { ImGui::End(); return; }
    if (!app.selectedAsset.empty()) { app.assetInspector.Draw(app); ImGui::End(); return; }   // a file
    if (app.HasUISelection()) { DrawUIInspector(app); ImGui::End(); return; }                  // a UI layer / element
    Brick* b = app.Selected();
    if (!b) {
        ImGui::TextDisabled("Select a brick in the Foundation Explorer or Scene view,\na UI element in the UI Layers tab,\nor a file in the Project panel to see its settings.");
        ImGui::End();
        return;
    }
    ImGui::PushID((void*)(uintptr_t)b->id);
    auto beginEdit = [&app]() { app.RecordUndo(); };

    // ---- Header: icon + active + name ----
    {
        float s = ImGui::GetFrameHeight();
        ImVec2 p = ImGui::GetCursorScreenPos();
        DrawBrickIcon(ImGui::GetWindowDrawList(), ImVec2(p.x + 2, p.y + s * 0.1f), s * 0.8f, b->HasVisibleComponents(), !b->IsActiveInHierarchy());
        ImGui::Dummy(ImVec2(s, s));
        ImGui::SameLine();
    }
    bool active = b->active;
    if (ImGui::Checkbox("##active", &active)) { app.RecordUndo(); b->active = active; }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    std::string name = b->name;
    if (ImGui::InputText("##name", &name)) b->name = name;
    if (ImGui::IsItemActivated()) app.RecordUndo();
    ImGui::TextDisabled("%s   id %llu", b->IsEmpty() ? "Empty brick" : "Brick", (unsigned long long)b->id);
    int hiddenCount = 0;
    for (auto& c : b->GetComponents()) if (c->IsHidden()) ++hiddenCount;
    if (hiddenCount > 0) {
        ImGui::SameLine();
        char label[48];
        std::snprintf(label, sizeof(label), "Show hidden (%d)", hiddenCount);
        ImGui::Checkbox(label, &m_showHidden);
    }

    // ---- Transform (every brick has one) ----
    if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginPopupContextItem("##tctx")) {
            if (ImGui::MenuItem("Reset")) { app.RecordUndo(); b->transform = Transform(); }
            ImGui::EndPopup();
        }
        if (ImGui::BeginTable("##transform", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_NoSavedSettings)) {
            ImGui::TableSetupColumn("l", ImGuiTableColumnFlags_WidthStretch, 0.25f);
            ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch, 0.75f);
            struct Row { const char* label; vec3* value; float speed; } rows[] = {
                { "Position", &b->transform.position, 0.05f },
                { "Rotation", &b->transform.rotation, 0.5f },
                { "Scale",    &b->transform.scale,    0.02f },
            };
            for (auto& r : rows) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(r.label);
                ImGui::TableSetColumnIndex(1);
                ImGui::SetNextItemWidth(-FLT_MIN);
                bool activated = false;
                if (DragVec3Colored(r.label, *r.value, r.speed, &activated)) app.MarkDirty();
                if (activated) app.RecordUndo();
            }
            ImGui::EndTable();
        }
    }

    // ---- Components ----
    Component* removeMe = nullptr;
    Component* resetMe = nullptr;
    int moveDir = 0; Component* moveMe = nullptr;

    for (size_t i = 0; i < b->GetComponents().size(); ++i) {
        Component* c = b->GetComponents()[i].get();
        if (c->IsHidden() && !m_showHidden) continue;
        ImGui::PushID((int)i);

        auto* missing = dynamic_cast<MissingComponent*>(c);
        std::string title = missing ? ("Missing: " + missing->missingType) : std::string(c->TypeName());
        if (const ComponentInfo* info = ComponentRegistry::Find(c->TypeName())) {
            size_t slash = info->menuPath.find_last_of('/');
            title = slash == std::string::npos ? info->menuPath : info->menuPath.substr(slash + 1);
        }
        std::string luaPath = LuaScriptPath(c);
        if (!luaPath.empty()) title += "  (" + fs::path(luaPath).stem().string() + ")";
        if (c->IsHidden()) title += "  (hidden)";

        // Header with an enable checkbox on it (like Unity)
        ImGui::SetNextItemAllowOverlap();
        const bool customScript = IsCustomScript(c);
        std::string pad = customScript ? "          " : "      ";      // room for the script icon
        bool open = ImGui::CollapsingHeader((pad + title + "###hdr").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        bool headerHovered = ImGui::IsItemHovered();
        ImVec2 hdrMin = ImGui::GetItemRectMin();
        if (ImGui::BeginPopupContextItem("##cctx")) {
            if (ImGui::MenuItem("View Script")) {
                std::string path; int line = 0;
                std::string type = missing ? missing->missingType : std::string(c->TypeName());
                if (!luaPath.empty()) app.codeViewer.Open(luaPath, 1);
                else if (CodeViewerPanel::FindComponentSource(type, path, line)) app.codeViewer.Open(path, line);
                else Log::Warn("Couldn't find the source of '%s' in Assets/ or Plugins/", type.c_str());
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Reset"))       resetMe = c;
            if (ImGui::MenuItem("Move Up", nullptr, false, i > 0)) { moveMe = c; moveDir = -1; }
            if (ImGui::MenuItem("Move Down", nullptr, false, i + 1 < b->GetComponents().size())) { moveMe = c; moveDir = 1; }
            ImGui::Separator();
            if (ImGui::MenuItem("Copy Component")) g_componentClipboard = SceneSerializer::SerializeComponent(c).dump();
            bool canPaste = false;
            if (!g_componentClipboard.empty()) {
                try { canPaste = Json::parse(g_componentClipboard).value("type", "") == c->TypeName(); } catch (...) {}
            }
            if (ImGui::MenuItem("Paste Values", nullptr, false, canPaste)) {
                app.RecordUndo();
                Json j = Json::parse(g_componentClipboard);
                JsonReader reader(j["data"]);
                c->Reflect(reader);
                c->OnValidate();
            }
            ImGui::Separator();
            if (ImGui::MenuItem(c->IsHidden() ? "Unhide Component" : "Hide Component")) {
                app.RecordUndo();
                c->SetHidden(!c->IsHidden());
            }
            if (ImGui::MenuItem("Remove Component")) removeMe = c;
            ImGui::EndPopup();
        }
        if (headerHovered) ImGui::SetTooltip(customScript ? "Custom script (yours, not a standard Plugins component)\nRight-click > View Script to read it"
                                                          : "Right-click for Reset / Remove / Copy");
        ImVec2 after = ImGui::GetCursorPos();
        ImGui::SetCursorScreenPos(ImVec2(hdrMin.x + ImGui::GetFontSize() + 6.0f, hdrMin.y));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1, 1));
        bool en = c->enabled;
        if (ImGui::Checkbox("##enabled", &en)) { app.RecordUndo(); c->enabled = en; }
        ImGui::PopStyleVar();
        if (customScript) {
            float fs = ImGui::GetFontSize();
            ImVec2 iconPos(ImGui::GetItemRectMax().x + 5.0f, hdrMin.y + (ImGui::GetFrameHeight() - fs) * 0.5f);
            DrawScriptIcon(ImGui::GetWindowDrawList(), iconPos, fs, !c->enabled);
        }
        ImGui::SetCursorPos(after);

        if (open) {
            ImGui::Indent(6.0f);
            if (missing) {
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "The type '%s' doesn't exist (yet).", missing->missingType.c_str());
                ImGui::TextWrapped("Probably a script that failed to compile, or was renamed. Its saved values are kept "
                                   "and come back once it compiles again. Check the Console.");
                if (ImGui::Button("Remove")) removeMe = c;
            } else {
                InspectorReflector r(&app.scene, beginEdit);
                r.Begin("##fields");
                c->Reflect(r);
                r.End();
                if (r.changed) { c->OnValidate(); app.MarkDirty(); }
            }
            ImGui::Unindent(6.0f);
            ImGui::Spacing();
        }
        ImGui::PopID();
    }

    // Apply structural changes after the loop (don't modify the list while drawing it)
    if (removeMe) { app.RecordUndo(); b->RemoveComponent(removeMe); }
    if (moveMe)   { app.RecordUndo(); b->MoveComponent(moveMe, moveDir); }
    if (resetMe) {
        app.RecordUndo();
        if (auto fresh = ComponentRegistry::Create(resetMe->TypeName())) {
            Json defaults = Json::object();
            JsonWriter w(defaults);
            fresh->Reflect(w);
            JsonReader rd(defaults);
            resetMe->Reflect(rd);
            resetMe->OnValidate();
        }
    }

    ImGui::Separator();
    DrawAddComponent(app, b);
    ImGui::PopID();
    ImGui::End();
}

void InspectorPanel::DrawAddComponent(EditorApp& app, Brick* b)
{
    float w = std::min(260.0f, ImGui::GetContentRegionAvail().x);
    ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - w) * 0.5f + ImGui::GetCursorPosX());
    if (ImGui::Button("Add Component", ImVec2(w, 0))) { ImGui::OpenPopup("AddComponent"); m_search[0] = '\0'; }

    if (ImGui::BeginPopup("AddComponent")) {
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(250);
        ImGui::InputTextWithHint("##search", "Search...", m_search, sizeof(m_search));
        ImGui::Separator();

        auto all = ComponentRegistry::All();
        if (all.empty()) ImGui::TextDisabled("Plugins aren't compiled yet - see Console.");

        uint64_t id = b->id;
        auto add = [&](const ComponentInfo* info) {
            std::string type = info->name;
            app.Defer([&app, id, type] { if (Brick* x = app.scene.Find(id)) { app.RecordUndo(); app.AddComponent(x, type); } });
            ImGui::CloseCurrentPopup();
        };

        auto newScript = [&] {            // Scripting > New C++ Script...: name it, then it's made and added
            m_newScript = true;
            m_newScriptBrick = id;
            std::snprintf(m_newScriptName, sizeof(m_newScriptName), "NewScript");
            ImGui::CloseCurrentPopup();
        };
        if (m_search[0]) {                // flat filtered list
            for (const ComponentInfo* info : all)
                if (ContainsNoCase(info->menuPath, m_search) && ImGui::Selectable(info->menuPath.c_str())) add(info);
            if (ContainsNoCase("Scripting/New C++ Script...", m_search) && ImGui::Selectable("Scripting/New C++ Script...")) newScript();
        } else {                          // grouped by category: "Physics/Box Collider"
            std::map<std::string, std::vector<const ComponentInfo*>> groups;
            groups["Scripting"];          // always there: it has New C++ Script...
            for (const ComponentInfo* info : all) {
                size_t slash = info->menuPath.find('/');
                groups[slash == std::string::npos ? "Other" : info->menuPath.substr(0, slash)].push_back(info);
            }
            for (auto& g : groups) {
                if (ImGui::BeginMenu(g.first.c_str())) {
                    for (const ComponentInfo* info : g.second) {
                        size_t slash = info->menuPath.find('/');
                        std::string label = slash == std::string::npos ? info->menuPath : info->menuPath.substr(slash + 1);
                        if (ImGui::MenuItem(label.c_str())) add(info);
                    }
                    if (g.first == "Scripting") {
                        if (!g.second.empty()) ImGui::Separator();
                        if (ImGui::MenuItem("New C++ Script...")) newScript();
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("Makes a new C++ script in Assets/Scripts and adds it to this brick once it has compiled.\n"
                                              "Your C++ scripts are listed under Scripts.");
                    }
                    ImGui::EndMenu();
                }
            }
        }
        ImGui::EndPopup();
    }
    DrawNewScriptDialog(app);
}

void InspectorPanel::DrawNewScriptDialog(EditorApp& app)
{
    if (m_newScript) { ImGui::OpenPopup("New C++ Script"); m_newScript = false; }
    if (!ImGui::BeginPopupModal("New C++ Script", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    bool enter = ImGui::InputText("Name", m_newScriptName, sizeof(m_newScriptName), ImGuiInputTextFlags_EnterReturnsTrue);
    std::string cls = ScriptClassName(m_newScriptName);
    std::string file = "Assets/Scripts/" + cls + ".cpp";
    std::error_code ec;
    bool exists = std::filesystem::exists(file, ec);
    ImGui::TextDisabled("%s", file.c_str());
    if (exists) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "That script already exists - it will be added as it is.");
    ImGui::TextDisabled("It's added to the brick once the editor has compiled it.");
    if ((ImGui::Button("Create", ImVec2(110, 0)) || enter) && m_newScriptName[0]) {
        bool ok = true;
        if (!exists) {
            std::filesystem::create_directories("Assets/Scripts", ec);
            std::ofstream out(file, std::ios::binary);
            out << CppScriptTemplate(cls);
            ok = (bool)out;
            if (ok) Log::Info("Created %s", file.c_str());
            else Log::Error("Couldn't write %s", file.c_str());
        }
        if (ok) {
            uint64_t brick = m_newScriptBrick;
            if (ComponentRegistry::Find(cls))            // already compiled: add it now
                app.Defer([&app, brick, cls] { if (Brick* b = app.scene.Find(brick)) { app.RecordUndo(); app.AddComponent(b, cls); } });
            else { app.AddScriptWhenCompiled(brick, cls); app.Recompile(); }
            app.codeViewer.Open(file);
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(110, 0))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace BE
