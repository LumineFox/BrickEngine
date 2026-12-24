// =============================================================================
//  Scene Settings tab (next to the Inspector): sky, ambient light, fog and
//  baking for the open scene. It edits the SceneSettings component, which lives
//  on a hidden brick called "Scene Settings" (one per scene).
// =============================================================================
#include "EditorApp.h"
#include "InspectorReflector.h"
#include "imgui.h"

namespace BE {

// The scene's SceneSettings component (found by type name: it lives in Plugins/)
static Component* FindSceneSettings(Scene& scene)
{
    for (Brick* b : scene.AllBricks())
        for (auto& c : b->GetComponents())
            if (std::string(c->TypeName()) == "SceneSettings") return c.get();
    return nullptr;
}

void SceneSettingsPanel::Draw(EditorApp& app)
{
    if (!ImGui::Begin("Scene Settings", &app.showSceneSettings)) { ImGui::End(); return; }

    Component* settings = FindSceneSettings(app.scene);
    if (!settings) {
        ImGui::TextWrapped("This scene has no Scene Settings yet (sky, ambient light, fog, baking).");
        ImGui::Spacing();
        if (!ComponentRegistry::Find("SceneSettings"))
            ImGui::TextDisabled("Waiting for Plugins to compile...");
        else if (ImGui::Button("Add Scene Settings", ImVec2(-FLT_MIN, 0)))
            app.Defer([&app] { app.EnsureSceneSettings(); });
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("Scene: %s", app.scene.name.c_str());
    ImGui::Separator();
    InspectorReflector r(&app.scene, [&app]() { app.RecordUndo(); });
    r.Begin("##sceneSettings");
    settings->Reflect(r);
    r.End();
    if (r.changed) { settings->OnValidate(); app.MarkDirty(); }
    ImGui::End();
}

} // namespace BE
