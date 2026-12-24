// UI Layers tab (next to the Foundation Explorer): the scene's UI layers and their elements.
// UI is its own object system, so it never clutters the brick tree.
//   + Layer      a Screen layer (over the Game view) or a World layer (a panel in the 3D scene)
//   + Element    Panel, Text, Image, Button, Toggle, Slider - under the selected element or layer
//   Drag elements onto each other to nest them, onto the top/bottom edge to reorder.
#include "EditorApp.h"
#include "UIRenderer.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <algorithm>

namespace BE {

UILayer* EditorApp::SelectedUILayer() const
{
    if (selectedUIElement) { UILayer* l = nullptr; if (scene.UI().FindElement(selectedUIElement, &l)) return l; }
    return selectedUILayer ? scene.UI().FindLayer(selectedUILayer) : nullptr;
}

UIElement* EditorApp::SelectedUIElement() const
{
    return selectedUIElement ? scene.UI().FindElement(selectedUIElement) : nullptr;
}

// Little icons: a screen for Screen layers, a cube for World layers, a type glyph for elements
static void LayerIcon(ImDrawList* dl, ImVec2 p, float s, bool world, bool dim)
{
    ImU32 c = ImGui::GetColorU32(ImVec4(0.55f, 0.80f, 1.0f, dim ? 0.4f : 1.0f));
    if (!world) {
        dl->AddRect(ImVec2(p.x + 1, p.y + s * 0.15f), ImVec2(p.x + s - 1, p.y + s * 0.72f), c, 2.0f, 0, 1.5f);
        dl->AddLine(ImVec2(p.x + s * 0.5f, p.y + s * 0.72f), ImVec2(p.x + s * 0.5f, p.y + s * 0.88f), c, 1.5f);
        dl->AddLine(ImVec2(p.x + s * 0.25f, p.y + s * 0.88f), ImVec2(p.x + s * 0.75f, p.y + s * 0.88f), c, 1.5f);
    } else {
        float a = s * 0.22f;
        ImVec2 f0(p.x + 1, p.y + a + 1), f1(p.x + s - a - 1, p.y + s - 1);
        dl->AddRect(f0, f1, c, 0, 0, 1.4f);
        dl->AddLine(f0, ImVec2(f0.x + a, f0.y - a), c, 1.4f);
        dl->AddLine(ImVec2(f1.x, f0.y), ImVec2(f1.x + a, f0.y - a), c, 1.4f);
        dl->AddLine(ImVec2(f1.x, f1.y), ImVec2(f1.x + a, f1.y - a), c, 1.4f);
        dl->AddLine(ImVec2(f0.x + a, f0.y - a), ImVec2(f1.x + a, f0.y - a), c, 1.4f);
        dl->AddLine(ImVec2(f1.x + a, f0.y - a), ImVec2(f1.x + a, f1.y - a), c, 1.4f);
    }
}

static void ElementIcon(ImDrawList* dl, ImVec2 p, float s, UIType t, bool dim)
{
    ImU32 c = ImGui::GetColorU32(ImVec4(0.85f, 0.85f, 0.88f, dim ? 0.35f : 0.95f));
    ImU32 acc = ImGui::GetColorU32(ImVec4(0.35f, 0.65f, 1.0f, dim ? 0.35f : 1.0f));
    ImVec2 a(p.x + 1, p.y + s * 0.18f), b(p.x + s - 1, p.y + s * 0.82f);
    switch (t) {
        case UIType::Panel:  dl->AddRect(a, b, c, 2.0f, 0, 1.4f); break;
        case UIType::Text:
            dl->AddLine(ImVec2(a.x + 2, a.y + 1), ImVec2(b.x - 2, a.y + 1), c, 1.6f);
            dl->AddLine(ImVec2(p.x + s * 0.5f, a.y + 1), ImVec2(p.x + s * 0.5f, b.y), c, 1.6f); break;
        case UIType::Image:
            dl->AddRect(a, b, c, 1.0f, 0, 1.3f);
            dl->AddTriangleFilled(ImVec2(a.x + 2, b.y - 1), ImVec2(a.x + s * 0.4f, a.y + s * 0.3f), ImVec2(b.x - 2, b.y - 1), c); break;
        case UIType::Button: dl->AddRectFilled(a, b, acc, 4.0f); break;
        case UIType::Toggle:
            dl->AddRect(ImVec2(a.x + 2, a.y), ImVec2(a.x + 2 + (b.y - a.y), b.y), c, 2.0f, 0, 1.3f);
            dl->AddRectFilled(ImVec2(a.x + 5, a.y + 3), ImVec2(a.x - 1 + (b.y - a.y), b.y - 3), acc, 1.0f); break;
        case UIType::Slider: {
            float cy = p.y + s * 0.5f;
            dl->AddLine(ImVec2(a.x, cy), ImVec2(b.x, cy), c, 2.0f);
            dl->AddCircleFilled(ImVec2(p.x + s * 0.6f, cy), s * 0.2f, acc); break;
        }
    }
}

void UILayersPanel::BeginRename(uint64_t id)
{
    m_renamingId = id;
    m_focusRename = true;
    m_renameText.clear();
}

// Inline rename box. True when it's showing (the caller skips its normal label then)
bool UILayersPanel::RenameField(EditorApp& app, uint64_t id, std::string& name)
{
    if (m_renamingId != id) return false;
    if (m_focusRename) { m_renameText = name; ImGui::SetKeyboardFocusHere(); m_focusRename = false; }
    ImGui::SetNextItemWidth(-FLT_MIN);
    bool done = ImGui::InputText("##rename", &m_renameText, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (done || (!ImGui::IsItemActive() && !ImGui::IsItemFocused() && !m_focusRename)) {
        if (!m_renameText.empty() && m_renameText.find('/') == std::string::npos && m_renameText != name) {
            app.RecordUndo();
            name = m_renameText;
            app.MarkDirty();
        }
        m_renamingId = 0;
    }
    return true;
}

void UILayersPanel::AddElementMenu(EditorApp& app, UILayer* layer, UIElement* parent)
{
    static const UIType kTypes[] = { UIType::Panel, UIType::Text, UIType::Image, UIType::Button, UIType::Toggle, UIType::Slider };
    for (UIType t : kTypes) {
        if (ImGui::MenuItem(UITypeName(t))) {
            uint64_t layerId = layer->id, parentId = parent ? parent->id : 0;
            app.Defer([&app, layerId, parentId, t] {
                UILayer* l = app.scene.UI().FindLayer(layerId);
                if (!l) return;
                app.RecordUndo();
                UIElement* p = parentId ? app.scene.UI().FindElement(parentId) : nullptr;
                UIElement* e = app.scene.UI().AddElement(l, p, t);
                if (l->IsWorld() && !p) e->anchor = (int)UIAnchor::Center;
                app.SelectUI(l->id, e->id);
                app.MarkDirty();
            });
        }
    }
}

void UILayersPanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("UI Layers", &app.showUILayers)) { ImGui::End(); return; }
    UIDocument& doc = app.scene.UI();
    UILayer* selLayer = app.SelectedUILayer();
    UIElement* selElement = app.SelectedUIElement();

    // ---- toolbar ----
    if (ImGui::Button("+ Layer")) ImGui::OpenPopup("##newlayer");
    if (ImGui::BeginPopup("##newlayer")) {
        if (ImGui::MenuItem("Screen Layer", nullptr, false, true))
            app.Defer([&app] { app.RecordUndo(); UILayer* l = app.scene.UI().AddLayer("HUD", UISpace::Screen); app.SelectUI(l->id, 0); app.MarkDirty(); });
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drawn over the Game view (menus, HUD)");
        if (ImGui::MenuItem("World Layer"))
            app.Defer([&app] { app.RecordUndo(); UILayer* l = app.scene.UI().AddLayer("World UI", UISpace::World); app.SelectUI(l->id, 0); app.MarkDirty(); });
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("A flat panel in the 3D scene (signs, screens, health bars)");
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!selLayer);
    if (ImGui::Button("+ Element")) ImGui::OpenPopup("##newelement");
    ImGui::EndDisabled();
    if (!selLayer && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Select a layer first");
    if (selLayer && ImGui::BeginPopup("##newelement")) {
        ImGui::TextDisabled(selElement ? "Inside '%s'" : "In layer '%s'", selElement ? selElement->name.c_str() : selLayer->name.c_str());
        AddElementMenu(app, selLayer, selElement);
        ImGui::EndPopup();
    }
    ImGui::Separator();

    if (doc.layers.empty()) {
        ImGui::TextWrapped("No UI layers in this scene yet.");
        ImGui::TextDisabled("+ Layer > Screen Layer: menus and HUD over the game.\n+ Layer > World Layer: a panel placed in the 3D scene.");
    }

    ImGui::BeginChild("##uitree");
    for (size_t i = 0; i < doc.layers.size(); ++i) {
        ImGui::PushID((int)i);
        DrawLayer(app, doc.layers[i].get());
        ImGui::PopID();
    }
    // empty space: deselect / new layer
    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, std::max(40.0f, ImGui::GetContentRegionAvail().y)));
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) app.SelectUI(0, 0);
    if (ImGui::BeginPopupContextItem("##emptyctx", ImGuiPopupFlags_MouseButtonRight)) {
        if (ImGui::MenuItem("New Screen Layer"))
            app.Defer([&app] { app.RecordUndo(); UILayer* l = app.scene.UI().AddLayer("HUD", UISpace::Screen); app.SelectUI(l->id, 0); app.MarkDirty(); });
        if (ImGui::MenuItem("New World Layer"))
            app.Defer([&app] { app.RecordUndo(); UILayer* l = app.scene.UI().AddLayer("World UI", UISpace::World); app.SelectUI(l->id, 0); app.MarkDirty(); });
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::End();
}

void UILayersPanel::DrawLayer(EditorApp& app, UILayer* layer)
{
    bool selected = app.selectedUILayer == layer->id && app.selectedUIElement == 0;
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen |
                               ImGuiTreeNodeFlags_FramePadding;
    if (selected) flags |= ImGuiTreeNodeFlags_Selected;
    if (layer->elements.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
    bool renaming = m_renamingId == layer->id;
    bool open = ImGui::TreeNodeEx("##layer", flags | (renaming ? ImGuiTreeNodeFlags_AllowOverlap : 0), "%s", "");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) app.SelectUI(layer->id, 0);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) BeginRename(layer->id);

    // drop an element on a layer: it moves to the top level of that layer
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("UI_ELEMENT")) {
            uint64_t id = *(const uint64_t*)p->Data, layerId = layer->id;
            app.Defer([&app, id, layerId] {
                UIElement* e = app.scene.UI().FindElement(id);
                UILayer* l = app.scene.UI().FindLayer(layerId);
                if (!e || !l) return;
                app.RecordUndo();
                if (app.scene.UI().MoveElement(e, l, nullptr, nullptr)) app.MarkDirty();
            });
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("##layerctx")) {
        app.SelectUI(layer->id, 0);
        if (ImGui::BeginMenu("Add Element")) { AddElementMenu(app, layer, nullptr); ImGui::EndMenu(); }
        if (ImGui::MenuItem("Rename", "F2")) BeginRename(layer->id);
        if (ImGui::MenuItem("Duplicate", "Ctrl+D")) app.Defer([&app] { app.DuplicateSelected(); });
        if (ImGui::MenuItem("Delete", "Del")) app.Defer([&app] { app.DeleteSelected(); });
        ImGui::Separator();
        uint64_t id = layer->id;
        auto move = [&app, id](int dir) {
            auto& v = app.scene.UI().layers;
            for (size_t i = 0; i < v.size(); ++i)
                if (v[i]->id == id) {
                    size_t j = (size_t)((int)i + dir);
                    if (j < v.size()) { app.RecordUndo(); std::swap(v[i], v[j]); std::swap(v[i]->sortOrder, v[j]->sortOrder); app.MarkDirty(); }
                    break;
                }
        };
        if (ImGui::MenuItem("Move Up"))   app.Defer([move] { move(-1); });
        if (ImGui::MenuItem("Move Down")) app.Defer([move] { move(+1); });
        ImGui::EndPopup();
    }

    // icon, visibility, name
    ImGui::SameLine();
    float s = ImGui::GetTextLineHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    LayerIcon(ImGui::GetWindowDrawList(), ImVec2(p.x, p.y + ImGui::GetStyle().FramePadding.y), s, layer->IsWorld(), !layer->visible);
    ImGui::Dummy(ImVec2(s, s));
    ImGui::SameLine();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1, 1));
    bool vis = layer->visible;
    if (ImGui::Checkbox("##vis", &vis)) { app.RecordUndo(); layer->visible = vis; app.MarkDirty(); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Visible");
    ImGui::PopStyleVar();
    ImGui::SameLine();
    if (!RenameField(app, layer->id, layer->name)) {
        if (!layer->visible) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted(layer->name.c_str());
        if (!layer->visible) ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled(layer->IsWorld() ? "World" : "Screen");
    }

    if (open) {
        for (size_t i = 0; i < layer->elements.size(); ++i) {
            ImGui::PushID((int)i);
            DrawElement(app, layer, layer->elements[i].get());
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
}

void UILayersPanel::DrawElement(EditorApp& app, UILayer* layer, UIElement* e)
{
    bool selected = app.selectedUIElement == e->id;
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
    if (selected) flags |= ImGuiTreeNodeFlags_Selected;
    if (e->children.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
    bool renaming = m_renamingId == e->id;
    bool open = ImGui::TreeNodeEx("##el", flags | (renaming ? ImGuiTreeNodeFlags_AllowOverlap : 0), "%s", "");
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) app.SelectUI(layer->id, e->id);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) BeginRename(e->id);

    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload("UI_ELEMENT", &e->id, sizeof(uint64_t));
        ImGui::Text("%s", e->name.c_str());
        ImGui::EndDragDropSource();
    }
    // drop zones: top quarter = before, bottom quarter = after, middle = inside
    if (ImGui::BeginDragDropTarget()) {
        ImVec2 mn = ImGui::GetItemRectMin(), mx = ImGui::GetItemRectMax();
        float y = ImGui::GetMousePos().y, h = mx.y - mn.y;
        int zone = y < mn.y + h * 0.25f ? -1 : (y > mx.y - h * 0.25f ? 1 : 0);
        if (zone != 0) {
            float ly = zone < 0 ? mn.y : mx.y;
            ImGui::GetWindowDrawList()->AddLine(ImVec2(mn.x, ly), ImVec2(mx.x, ly), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.0f);
        }
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("UI_ELEMENT", zone == 0 ? 0 : ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
            uint64_t dragged = *(const uint64_t*)p->Data, target = e->id, layerId = layer->id;
            app.Defer([&app, dragged, target, layerId, zone] {
                UIDocument& doc = app.scene.UI();
                UIElement* d = doc.FindElement(dragged);
                UIElement* t = doc.FindElement(target);
                UILayer* l = doc.FindLayer(layerId);
                if (!d || !t || !l || d == t) return;
                app.RecordUndo();
                bool ok = false;
                if (zone == 0) ok = doc.MoveElement(d, l, t, nullptr);
                else {
                    auto& sib = doc.SiblingsOf(t);
                    UIElement* before = t;
                    if (zone > 0) {
                        auto it = std::find_if(sib.begin(), sib.end(), [&](auto& x) { return x.get() == t; });
                        before = (it != sib.end() && it + 1 != sib.end()) ? (it + 1)->get() : nullptr;
                        if (before == d) return;
                    }
                    ok = doc.MoveElement(d, l, t->parent, before);
                }
                if (ok) app.MarkDirty();
            });
        }
        ImGui::EndDragDropTarget();
    }
    if (ImGui::BeginPopupContextItem("##elctx")) {
        app.SelectUI(layer->id, e->id);
        if (ImGui::BeginMenu("Add Child")) { AddElementMenu(app, layer, e); ImGui::EndMenu(); }
        if (ImGui::MenuItem("Rename", "F2")) BeginRename(e->id);
        if (ImGui::MenuItem("Duplicate", "Ctrl+D")) app.Defer([&app] { app.DuplicateSelected(); });
        if (ImGui::MenuItem("Delete", "Del")) app.Defer([&app] { app.DeleteSelected(); });
        ImGui::Separator();
        if (ImGui::MenuItem("Copy Path (for scripts)")) ImGui::SetClipboardText(app.scene.UI().PathOf(e).c_str());
        ImGui::EndPopup();
    }

    ImGui::SameLine();
    float s = ImGui::GetTextLineHeight();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ElementIcon(ImGui::GetWindowDrawList(), p, s, e->Type(), !e->visible);
    ImGui::Dummy(ImVec2(s, s));
    ImGui::SameLine();
    if (!RenameField(app, e->id, e->name)) {
        if (!e->visible) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted(e->name.c_str());
        if (!e->visible) ImGui::PopStyleColor();
    }

    if (open) {
        for (size_t i = 0; i < e->children.size(); ++i) {
            ImGui::PushID((int)i);
            DrawElement(app, layer, e->children[i].get());
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
}

// ============================ Game view editing ================================
// Edit mode only: click an element to select it, drag it to move it, drag the orange corner to resize.
void UILayersPanel::GameViewEdit(EditorApp& app, ImVec2 imageMin, float displayScale, const vec2& gameSize, bool hovered)
{
    UIDocument& doc = app.scene.UI();
    ImVec2 mouse = ImGui::GetMousePos();
    vec2 gamePx((mouse.x - imageMin.x) / displayScale, (mouse.y - imageMin.y) / displayScale);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // selection outline (screen layers)
    UIElement* sel = app.SelectedUIElement();
    UILayer* selLayer = sel ? doc.LayerOf(sel) : nullptr;
    float selScale = 1.0f;
    bool selOnScreen = sel && selLayer && !selLayer->IsWorld() && selLayer->visible;
    if (selOnScreen) {
        selScale = selLayer->ScreenScale(gameSize);
        UIRender::DrawSelection(dl, *sel, imageMin, selScale * displayScale, true);
    }

    if (m_dragMode != 0) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || !selOnScreen) { m_dragMode = 0; return; }
        vec2 delta = (gamePx - m_dragLast) / selScale;
        m_dragLast = gamePx;
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        if (!m_undoRecorded) { app.RecordUndo(); m_undoRecorded = true; }   // only when something really moves
        if (m_dragMode == 1) {
            if (sel->anchor == (int)UIAnchor::Stretch) { sel->margins.x += delta.x; sel->margins.z -= delta.x; sel->margins.y += delta.y; sel->margins.w -= delta.y; }
            else sel->position += delta;
        } else {
            if (sel->anchor == (int)UIAnchor::Stretch) { sel->margins.z -= delta.x; sel->margins.w -= delta.y; }
            else {
                // keep the top-left corner where it is while the size changes (the anchor point moves with it)
                static const vec2 kAnchor[9] = { {0, 0}, {0.5f, 0}, {1, 0}, {0, 0.5f}, {0.5f, 0.5f}, {1, 0.5f}, {0, 1}, {0.5f, 1}, {1, 1} };
                vec2 a = kAnchor[std::clamp(sel->anchor, 0, 8)];
                vec2 newSize = glm::max(sel->size + delta, vec2(4.0f));
                sel->position += a * (newSize - sel->size);
                sel->size = newSize;
            }
        }
        app.MarkDirty();
        return;
    }

    if (!hovered || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;

    // the resize handle of the selected element?
    if (selOnScreen) {
        float s = selScale * displayScale;
        ImVec2 corner(imageMin.x + sel->rect.max.x * s, imageMin.y + sel->rect.max.y * s);
        if (std::fabs(mouse.x - corner.x) <= UIRender::kHandleSize && std::fabs(mouse.y - corner.y) <= UIRender::kHandleSize) {
            m_undoRecorded = false;
            m_dragMode = 2;
            m_dragLast = gamePx;
            return;
        }
    }
    // topmost element under the mouse, top screen layer first
    std::vector<UILayer*> order = doc.ScreenLayersInDrawOrder();
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        UILayer* l = *it;
        if (!l->visible) continue;
        float s = l->ScreenScale(gameSize);
        l->Layout(gameSize / s);
        if (UIElement* hit = doc.HitTest(l, gamePx / s, false)) {
            // clicking inside the already-selected element (or its parent chain) keeps it: drag it
            UIElement* pick = hit;
            if (sel) for (UIElement* q = hit; q; q = q->parent) if (q == sel) { pick = sel; break; }
            app.SelectUI(l->id, pick->id);
            m_undoRecorded = false;
            m_dragMode = 1;
            m_dragLast = gamePx;
            return;
        }
    }
}

} // namespace BE
