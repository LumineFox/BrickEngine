// Foundation Explorer: the tree of Bricks in the scene (Unity: Hierarchy).  Drag a brick onto another to make it
// a child ("a brick under a brick"); drop on the top/bottom edge to reorder.
#include "EditorApp.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "Core/JsonReflect.h"
#include <cstring>
#include <filesystem>
#include <cctype>

namespace BE {

static bool MatchesFilter(const Brick* b, const char* filter)
{
    if (!filter[0]) return true;
    std::string name = b->name, f = filter;
    for (auto& c : name) c = (char)std::tolower((unsigned char)c);
    for (auto& c : f) c = (char)std::tolower((unsigned char)c);
    if (name.find(f) != std::string::npos) return true;
    for (const Brick* c : b->GetChildren()) if (MatchesFilter(c, filter)) return true;
    return false;
}

// Toy-brick icon, drawn with lines/rectangles (no image files needed).
//   filled  = the brick has components (bright, solid)
//   outline = empty brick (no components)
void DrawBrickIcon(ImDrawList* dl, ImVec2 pos, float size, bool filled, bool dim)
{
    float w = size, h = size * 0.55f;                 // body
    float studW = size * 0.26f, studH = size * 0.18f;
    ImVec2 bodyMin(pos.x, pos.y + size - h), bodyMax(pos.x + w, pos.y + size);
    ImVec2 s1Min(pos.x + size * 0.14f, bodyMin.y - studH), s1Max(s1Min.x + studW, bodyMin.y);
    ImVec2 s2Min(pos.x + size * 0.60f, bodyMin.y - studH), s2Max(s2Min.x + studW, bodyMin.y);
    float alpha = dim ? 0.45f : 1.0f;
    float r = size * 0.08f;
    if (filled) {
        ImU32 fill = ImGui::GetColorU32(ImVec4(0.95f, 0.36f, 0.20f, alpha));   // bright brick orange-red
        ImU32 top  = ImGui::GetColorU32(ImVec4(1.00f, 0.55f, 0.38f, alpha));   // lighter studs
        ImU32 edge = ImGui::GetColorU32(ImVec4(0.55f, 0.16f, 0.08f, alpha));
        dl->AddRectFilled(s1Min, s1Max, top, r * 0.5f);
        dl->AddRectFilled(s2Min, s2Max, top, r * 0.5f);
        dl->AddRectFilled(bodyMin, bodyMax, fill, r);
        dl->AddRect(bodyMin, bodyMax, edge, r, 0, 1.0f);
    } else {
        ImU32 line = ImGui::GetColorU32(ImVec4(0.75f, 0.75f, 0.75f, alpha));   // outline only
        dl->AddRect(s1Min, ImVec2(s1Max.x, s1Max.y + 0.5f), line, r * 0.5f, ImDrawFlags_RoundCornersTop, 1.2f);
        dl->AddRect(s2Min, ImVec2(s2Max.x, s2Max.y + 0.5f), line, r * 0.5f, ImDrawFlags_RoundCornersTop, 1.2f);
        dl->AddRect(bodyMin, bodyMax, line, r, 0, 1.2f);
    }
}

// Script-file icon, like the old Windows 7 .js icon: a white sheet of paper with
// the top-right corner folded over and a few lines of "code" on it.
void DrawScriptIcon(ImDrawList* dl, ImVec2 pos, float size, bool dim)
{
    float a = dim ? 0.45f : 1.0f;
    float w = size * 0.74f, h = size, fold = w * 0.34f;
    float x = pos.x + (size - w) * 0.5f, y = pos.y;
    ImU32 paper   = ImGui::GetColorU32(ImVec4(0.98f, 0.98f, 0.97f, a));
    ImU32 edge    = ImGui::GetColorU32(ImVec4(0.42f, 0.44f, 0.48f, a));
    ImU32 flap    = ImGui::GetColorU32(ImVec4(0.80f, 0.82f, 0.86f, a));
    ImU32 inkBlue = ImGui::GetColorU32(ImVec4(0.30f, 0.48f, 0.78f, a));
    ImU32 inkGray = ImGui::GetColorU32(ImVec4(0.55f, 0.57f, 0.62f, a));

    ImVec2 page[5] = { ImVec2(x, y), ImVec2(x + w - fold, y), ImVec2(x + w, y + fold), ImVec2(x + w, y + h), ImVec2(x, y + h) };
    dl->AddConvexPolyFilled(page, 5, paper);
    dl->AddPolyline(page, 5, edge, ImDrawFlags_Closed, 1.0f);
    // folded corner
    ImVec2 corner[3] = { ImVec2(x + w - fold, y), ImVec2(x + w - fold, y + fold), ImVec2(x + w, y + fold) };
    dl->AddTriangleFilled(corner[0], corner[1], corner[2], flap);
    dl->AddPolyline(corner, 3, edge, ImDrawFlags_Closed, 1.0f);
    // lines of code (indented like a script)
    float lx = x + w * 0.18f, lh = std::max(1.0f, size * 0.07f);
    struct { float indent, length; ImU32 col; } lines[] = {
        { 0.00f, 0.42f, inkBlue }, { 0.14f, 0.50f, inkGray }, { 0.14f, 0.36f, inkGray }, { 0.00f, 0.22f, inkBlue } };
    float ly = y + h * 0.40f;
    for (auto& l : lines) {
        float x0 = lx + w * l.indent;
        dl->AddRectFilled(ImVec2(x0, ly), ImVec2(std::min(x0 + w * l.length, x + w * 0.86f), ly + lh), l.col);
        ly += h * 0.14f;
    }
}

bool IsCustomScript(const Component* c)
{
    if (!c) return false;
    std::string type = c->TypeName();
    if (type == "LuaScript") return true;
    const ComponentInfo* info = ComponentRegistry::Find(type);
    return info && info->module == "Scripts";      // compiled from the project's Assets/ folder
}

std::vector<std::string> CustomScriptNames(const Brick* b)
{
    std::vector<std::string> names;
    for (auto& c : b->GetComponents()) {
        if (!IsCustomScript(c.get())) continue;
        if (std::string(c->TypeName()) == "LuaScript") {
            Json data;
            JsonWriter w(data);
            c->Reflect(w);
            std::string path = data.value("Script", std::string());
            names.push_back(path.empty() ? "Lua Script (no file)" : std::filesystem::path(path).filename().string());
        } else {
            names.push_back(std::string(c->TypeName()) + " (C++)");
        }
    }
    return names;
}

void HierarchyPanel::BeginRename(uint64_t id)
{
    m_renamingId = id;
    m_focusRename = true;
    m_renameAge = 0;
    m_renameText.clear();
}

void HierarchyPanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("Foundation Explorer", &app.showHierarchy)) { ImGui::End(); return; }

    if (ImGui::Button("+")) ImGui::OpenPopup("CreateBrick");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Create a brick");
    if (ImGui::BeginPopup("CreateBrick")) { DrawCreateBrickMenu(app, nullptr); ImGui::EndPopup(); }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
    ImGui::InputTextWithHint("##filter", "Search...", m_filter, sizeof(m_filter));
    ImGui::SameLine();
    ImGui::Checkbox("##showHidden", &m_showHidden);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Show hidden bricks (like Scene Settings)");
    ImGui::Separator();

    ImGui::BeginChild("##tree");
    ImGui::TextDisabled("%s", app.scene.name.c_str());
    for (Brick* root : std::vector<Brick*>(app.scene.Roots()))
        if (MatchesFilter(root, m_filter) && (m_showHidden || !root->hideInExplorer)) DrawNode(app, root);

    // Empty space below the tree: drop here to un-parent, right-click to create
    ImVec2 rest = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("##empty", ImVec2(std::max(rest.x, 1.0f), std::max(rest.y, 40.0f)));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) app.Select(nullptr);
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("BRICK")) {
            uint64_t id = *(const uint64_t*)p->Data;
            app.Defer([&app, id] {
                if (Brick* b = app.scene.Find(id)) { app.RecordUndo(); b->SetParent(nullptr); }
            });
        }
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("ASSET_PATH"))
            app.DropAsset((const char*)p->Data, nullptr);
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("##emptyctx", ImGuiPopupFlags_MouseButtonRight)) {
        DrawCreateBrickMenu(app, nullptr);
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::End();
}

void HierarchyPanel::DrawNode(EditorApp& app, Brick* b)
{
    ImGui::PushID((void*)(uintptr_t)b->id);
    bool selected = (app.selectedId == b->id);
    bool hasChildren = !b->GetChildren().empty();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen |
                               ImGuiTreeNodeFlags_FramePadding;
    if (selected) flags |= ImGuiTreeNodeFlags_Selected;
    if (!hasChildren) flags |= ImGuiTreeNodeFlags_Leaf;

    // The tree node itself has no text: the brick icon + name are drawn on top of it
    // (inactive bricks are dimmed).
    bool dim = !b->IsActiveInHierarchy();
    bool renaming = (m_renamingId == b->id);
    bool open = ImGui::TreeNodeEx("##node", flags | (renaming ? ImGuiTreeNodeFlags_AllowOverlap : 0), "%s", "");
    ImVec2 itemMin = ImGui::GetItemRectMin(), itemMax = ImGui::GetItemRectMax();
    float iconSize = ImGui::GetFontSize();
    ImVec2 iconPos(itemMin.x + ImGui::GetTreeNodeToLabelSpacing(), itemMin.y + (itemMax.y - itemMin.y - iconSize) * 0.5f);
    ImVec2 textPos(iconPos.x + iconSize + 6.0f, itemMin.y + (itemMax.y - itemMin.y - ImGui::GetFontSize()) * 0.5f);

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) app.Select(b);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) app.sceneView.FrameSelected(app);
    if (ImGui::IsItemHovered() && b->IsEmpty()) ImGui::SetTooltip("Empty brick (no components) - useful as a group / folder");
    else if (ImGui::IsItemHovered() && !b->HasVisibleComponents()) ImGui::SetTooltip("Only hidden components");
    else if (ImGui::IsItemHovered() && ImGui::GetIO().KeyAlt) ImGui::SetTooltip("%zu component(s)", b->GetComponents().size());

    // Drag source
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload("BRICK", &b->id, sizeof(uint64_t));
        ImGui::Text("%s", b->name.c_str());
        ImGui::EndDragDropSource();
    }
    // Drop target: top 25% = insert above, bottom 25% = insert below, middle = make child
    if (ImGui::BeginDragDropTarget()) {
        ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        float y = ImGui::GetMousePos().y, h = mx.y - mn.y;
        int zone = y < mn.y + h * 0.25f ? -1 : (y > mx.y - h * 0.25f ? 1 : 0);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 col = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
        if (zone == -1) dl->AddLine(ImVec2(mn.x, mn.y), ImVec2(mx.x, mn.y), col, 2.0f);
        if (zone == 1)  dl->AddLine(ImVec2(mn.x, mx.y), ImVec2(mx.x, mx.y), col, 2.0f);

        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("BRICK", zone == 0 ? 0 : ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            uint64_t dragged = *(const uint64_t*)p->Data;
            uint64_t target = b->id;
            app.Defer([&app, dragged, target, zone] {
                Brick* d = app.scene.Find(dragged);
                Brick* t = app.scene.Find(target);
                if (!d || !t || d == t || d->IsAncestorOf(t)) return;
                app.RecordUndo();
                if (zone == 0) { d->SetParent(t); return; }
                d->SetParent(t->GetParent());
                int index = t->GetSiblingIndex() + (zone == 1 ? 1 : 0);
                if (d->GetSiblingIndex() < index) --index;   // we were removed from before it
                d->SetSiblingIndex(index);
            });
        }
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("ASSET_PATH"))
            app.DropAsset((const char*)p->Data, b);   // as a child of this brick
        ImGui::EndDragDropTarget();
    }

    // Right-click menu
    if (ImGui::BeginPopupContextItem("##ctx")) {
        app.Select(b);
        if (ImGui::BeginMenu("Create Child")) { DrawCreateBrickMenu(app, b); ImGui::EndMenu(); }
        ImGui::Separator();
        if (ImGui::MenuItem("Rename", "F2")) BeginRename(b->id);
        if (ImGui::MenuItem("Duplicate", "Ctrl+D")) app.Defer([&app] { app.DuplicateSelected(); });
        if (ImGui::MenuItem("Delete", "Del")) app.Defer([&app] { app.DeleteSelected(); });
        ImGui::Separator();
        if (ImGui::MenuItem(b->active ? "Deactivate" : "Activate")) { app.RecordUndo(); b->active = !b->active; }
        if (b->GetParent() && ImGui::MenuItem("Unparent")) {
            uint64_t id = b->id;
            app.Defer([&app, id] { if (Brick* x = app.scene.Find(id)) { app.RecordUndo(); x->SetParent(nullptr); } });
        }
        ImGui::EndPopup();
    }

    // ---- icon + name (drawn after all interactions that use "the last item") ----
    ImDrawList* dl = ImGui::GetWindowDrawList();
    DrawBrickIcon(dl, iconPos, iconSize, b->HasVisibleComponents(), dim);

    // Script-file icon at the end of the row: this brick runs custom scripts
    std::vector<std::string> scripts = CustomScriptNames(b);
    if (!scripts.empty()) {
        ImVec2 sPos(itemMax.x - iconSize - 4.0f, iconPos.y);
        DrawScriptIcon(dl, sPos, iconSize, dim);
        if (ImGui::IsMouseHoveringRect(sPos, ImVec2(sPos.x + iconSize, sPos.y + iconSize)) && ImGui::IsWindowHovered()) {
            std::string tip = "Custom script" + std::string(scripts.size() > 1 ? "s" : "") + ":";
            for (auto& s : scripts) tip += "\n  " + s;
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
    if (renaming) {
        ImVec2 back = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(textPos.x - 2.0f, itemMin.y));
        if (m_focusRename) { ImGui::SetKeyboardFocusHere(); m_renameText = b->name; m_focusRename = false; }
        ImGui::SetNextItemWidth(std::max(60.0f, itemMax.x - textPos.x));
        bool done = ImGui::InputText("##rename", &m_renameText, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        ++m_renameAge;   // keyboard focus arrives a frame later, so don't end the rename too early
        if (done || (m_renameAge > 3 && !ImGui::IsItemActive())) {
            if (!m_renameText.empty() && m_renameText != b->name) { app.RecordUndo(); b->name = m_renameText; }
            m_renamingId = 0;
        }
        ImGui::SetCursorScreenPos(back);
    } else {
        ImU32 textCol = ImGui::GetColorU32(dim ? ImGuiCol_TextDisabled : ImGuiCol_Text);
        dl->AddText(textPos, textCol, b->name.c_str());
    }

    if (open) {
        for (Brick* c : std::vector<Brick*>(b->GetChildren()))
            if (MatchesFilter(c, m_filter) && (m_showHidden || !c->hideInExplorer)) DrawNode(app, c);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

} // namespace BE
