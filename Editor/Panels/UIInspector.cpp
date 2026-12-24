// The Inspector, when a UI layer or element is selected in the "UI Layers" tab.
#include "EditorApp.h"
#include "InspectorReflector.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

namespace BE {

static void NameRow(EditorApp& app, std::string& name)
{
    ImGui::SetNextItemWidth(-FLT_MIN);
    std::string edit = name;
    if (ImGui::InputText("##uiname", &edit) && !edit.empty() && edit.find('/') == std::string::npos) { name = edit; app.MarkDirty(); }
    if (ImGui::IsItemActivated()) app.RecordUndo();
}

void DrawUIInspector(EditorApp& app)
{
    UIDocument& doc = app.scene.UI();
    UIElement* e = app.SelectedUIElement();
    UILayer* layer = app.SelectedUILayer();
    if (!layer) { app.SelectUI(0, 0); return; }
    auto beginEdit = [&app]() { app.RecordUndo(); };

    if (e) {
        ImGui::PushID((void*)(uintptr_t)e->id);
        NameRow(app, e->name);
        std::string path = doc.PathOf(e);
        ImGui::TextDisabled("%s  in layer '%s'", UITypeName(e->Type()), layer->name.c_str());
        ImGui::TextDisabled("Path: %s", path.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(path.c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("For scripts:\n  C++:  UI::Find(\"%s\")\n  Lua:  UI.Find(\"%s\")", path.c_str(), path.c_str());

        if (ImGui::CollapsingHeader(UITypeName(e->Type()), ImGuiTreeNodeFlags_DefaultOpen)) {
            int typeBefore = e->type;
            InspectorReflector r(&app.scene, beginEdit);
            r.Begin("##uielement");
            e->Reflect(r);
            r.End();
            if (r.changed) {
                if (e->type != typeBefore) e->ApplyTypeDefaults();     // a new type starts with that type's look
                e->SetValue(e->value);
                app.MarkDirty();
            }
        }
        if (e->IsInteractive() && !e->eventBrick)
            ImGui::TextWrapped("Event: pick a brick with a Lua script and type one of its function names - it's called when this is %s. "
                               "Or from a script: UI::OnClick / UI.OnClick.", e->Type() == UIType::Button ? "clicked" : "changed");
        ImGui::PopID();
        return;
    }

    ImGui::PushID((void*)(uintptr_t)layer->id);
    NameRow(app, layer->name);
    ImGui::TextDisabled("UI Layer (%s)  -  %zu element%s at the top", layer->IsWorld() ? "World" : "Screen",
                        layer->elements.size(), layer->elements.size() == 1 ? "" : "s");
    if (ImGui::CollapsingHeader("UI Layer", ImGuiTreeNodeFlags_DefaultOpen)) {
        InspectorReflector r(&app.scene, beginEdit);
        r.Begin("##uilayer");
        layer->Reflect(r);
        r.End();
        if (r.changed) app.MarkDirty();
    }
    if (layer->IsWorld())
        ImGui::TextWrapped("World layers show up in the Scene view and the Game view as a flat panel (orange outline when selected). "
                           "Its buttons can be clicked in Play mode by aiming the mouse at it in the Game view.");
    else
        ImGui::TextWrapped("Screen layers are drawn over the Game view. In the Game view (not playing) you can click an element "
                           "to select it, drag it to move it, and drag its orange corner to resize it.");
    ImGui::PopID();
}

} // namespace BE
