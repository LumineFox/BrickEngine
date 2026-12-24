// Scene window: the editor camera view with grid, gizmos and click-selection.
#include "EditorApp.h"
#include "UIRenderer.h"
#include "Rendering/SceneRenderer.h"
#include "Graphics/DebugDraw.h"
#include "Graphics/Assets.h"
#include "imgui.h"
#include "ImGuizmo.h"
#include <algorithm>

namespace BE {

void SceneViewPanel::FrameSelected(EditorApp& app)
{
    Brick* b = app.Selected();
    if (!b) return;
    float radius = 1.0f;
    mat4 world = b->WorldMatrix();
    vec3 scale(glm::length(vec3(world[0])), glm::length(vec3(world[1])), glm::length(vec3(world[2])));
    radius = std::max(scale.x, std::max(scale.y, scale.z));
    camera.Frame(b->WorldPosition(), radius);
}

void SceneViewPanel::Draw(EditorApp& app, float dt)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool visible = ImGui::Begin("Scene", &app.showScene);
    ImGui::PopStyleVar();
    if (!visible) { ImGui::End(); return; }

    // ---- Small toolbar row ----
    ImGui::SetCursorPos(ImVec2(6, ImGui::GetCursorPosY() + 3));
    ImGui::Checkbox("Grid", &showGrid);    ImGui::SameLine();
    ImGui::Checkbox("Gizmos", &showGizmos); ImGui::SameLine();
    ImGui::Checkbox("Wireframe", &wireframe); ImGui::SameLine();
    ImGui::Checkbox("Post FX", &showPostFx); ImGui::SameLine();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Show Scene Settings > Post Processing in the Scene view");
    ImGui::SetNextItemWidth(90);
    ImGui::SliderFloat("Fly speed", &camera.flySpeed, 0.5f, 100.0f, "%.1f", ImGuiSliderFlags_Logarithmic);

    ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 4 || size.y < 4) { ImGui::End(); return; }
    m_fb.Resize((int)size.x, (int)size.y);
    float aspect = size.x / size.y;

    ImVec2 imagePos = ImGui::GetCursorScreenPos();
    bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                   ImGui::IsMouseHoveringRect(imagePos, ImVec2(imagePos.x + size.x, imagePos.y + size.y));
    bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);

    // WASD moves the camera while the Scene view is focused or hovered.
    // Tools: 1 Move, 2 Rotate, 3 Scale, 4 Global <-> Local (or the toolbar buttons)
    bool cameraBusy = camera.Update(dt, hovered, hovered || focused);
    if (cameraBusy && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) ImGui::SetWindowFocus();
    if ((hovered || focused) && !ImGui::GetIO().WantTextInput && !ImGui::GetIO().KeyCtrl && !ImGui::GetIO().KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) FrameSelected(app);
        if (!cameraBusy && !ImGuizmo::IsUsing()) {
            if (ImGui::IsKeyPressed(ImGuiKey_1, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad1, false)) gizmoOperation = 0;
            if (ImGui::IsKeyPressed(ImGuiKey_2, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad2, false)) gizmoOperation = 1;
            if (ImGui::IsKeyPressed(ImGuiKey_3, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad3, false)) gizmoOperation = 2;
            if (ImGui::IsKeyPressed(ImGuiKey_4, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad4, false)) localSpace = !localSpace;
        }
    }

    mat4 view = camera.View();
    mat4 proj = camera.Projection(aspect);

    // ---- Render the scene into the framebuffer ----
    m_fb.Bind();
    RenderView rv;
    rv.view = view;
    rv.projection = proj;
    rv.cameraPosition = camera.Position();
    rv.clearColor = vec4(0.16f, 0.17f, 0.19f, 1.0f);
    rv.time = app.scene.IsPlaying() ? app.scene.Time() : 0.0f;
    rv.wireframe = wireframe;
    rv.target = &m_fb;
    rv.postProcess = showPostFx;
    SceneRenderer::Render(app.scene, rv);

    if (showGrid) {
        float spacing = camera.distance > 60.0f ? 10.0f : 1.0f;
        DebugDraw::Grid(spacing * 50.0f, spacing, vec4(0.5f, 0.5f, 0.5f, 0.25f), vec4(1, 1, 1, 0.6f));
    }
    if (showGizmos) SceneRenderer::DrawGizmos(app.scene, app.Selected());
    if (showGizmos) UIRender::DrawWorldLayerGizmos(app.scene, app.SelectedUILayer(), camera.Position());
    Brick* sel = app.Selected();
    if (sel && sel->IsEmpty())        // empty brick: show a small cross
    {
        vec3 p = sel->WorldPosition();
        vec4 c(1.0f, 0.6f, 0.1f, 1.0f);
        DebugDraw::Line(p - vec3(0.3f, 0, 0), p + vec3(0.3f, 0, 0), c);
        DebugDraw::Line(p - vec3(0, 0.3f, 0), p + vec3(0, 0.3f, 0), c);
        DebugDraw::Line(p - vec3(0, 0, 0.3f), p + vec3(0, 0, 0.3f), c);
    }
    DebugDraw::Flush(view, proj, true);
    int dw = (int)(ImGui::GetIO().DisplaySize.x * ImGui::GetIO().DisplayFramebufferScale.x);
    int dh = (int)(ImGui::GetIO().DisplaySize.y * ImGui::GetIO().DisplayFramebufferScale.y);
    Framebuffer::BindDefault(dw, dh);

    // ---- Show it (OpenGL images are upside down for ImGui, so flip V) ----
    ImGui::Image((ImTextureID)(intptr_t)m_fb.ColorTexture(), size, ImVec2(0, 1), ImVec2(1, 0));

    // Drop a model (.obj/.fbx), a Skinmesh Foundation (.sf) or a scene from the Project window
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("ASSET_PATH")) {
            std::string path = (const char*)p->Data;
            Brick* under = nullptr;
            bool isMat = (path.size() > 4 && path.compare(path.size() - 4, 4, ".mat") == 0) || (path.size() > 5 && path.compare(path.size() - 5, 5, ".pmat") == 0);
            if (isMat) {   // a material: onto the brick under the mouse
                ImVec2 m = ImGui::GetMousePos();
                float nx = ((m.x - imagePos.x) / size.x) * 2.0f - 1.0f, ny = 1.0f - ((m.y - imagePos.y) / size.y) * 2.0f;
                mat4 inv = glm::inverse(proj * view);
                vec4 a = inv * vec4(nx, ny, -1.0f, 1.0f), b = inv * vec4(nx, ny, 1.0f, 1.0f);
                vec3 pa = vec3(a) / a.w, pb = vec3(b) / b.w;
                under = SceneRenderer::Pick(app.scene, Ray{ pa, glm::normalize(pb - pa) });
            }
            app.DropAsset(path, under);
        }
        ImGui::EndDragDropTarget();
    }

    // ---- Gizmo (move / rotate / scale) ----
    bool gizmoUsing = false;
    if (sel) {
        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(imagePos.x, imagePos.y, size.x, size.y);
        mat4 world = sel->WorldMatrix();
        ImGuizmo::OPERATION op = gizmoOperation == 0 ? ImGuizmo::TRANSLATE : gizmoOperation == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
        ImGuizmo::MODE mode = (localSpace || gizmoOperation == 2) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
        float snapValues[3];
        float s = gizmoOperation == 1 ? 15.0f : gizmoOperation == 2 ? 0.1f : 0.5f;
        snapValues[0] = snapValues[1] = snapValues[2] = s;
        bool snap = ImGui::GetIO().KeyCtrl;
        if (ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(proj), op, mode,
                                 glm::value_ptr(world), nullptr, snap ? snapValues : nullptr)) {
            sel->SetWorldMatrix(world);
            app.MarkDirty();
        }
        gizmoUsing = ImGuizmo::IsUsing();
        if (gizmoUsing && !m_gizmoWasUsing) app.RecordUndo();   // first frame of a drag
    }
    m_gizmoWasUsing = gizmoUsing;

    // ---- Click to select ----
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt &&
        !ImGuizmo::IsOver() && !gizmoUsing) {
        ImVec2 m = ImGui::GetMousePos();
        float nx = ((m.x - imagePos.x) / size.x) * 2.0f - 1.0f;
        float ny = 1.0f - ((m.y - imagePos.y) / size.y) * 2.0f;
        mat4 inv = glm::inverse(proj * view);
        vec4 nearP = inv * vec4(nx, ny, -1.0f, 1.0f);
        vec4 farP  = inv * vec4(nx, ny, 1.0f, 1.0f);
        vec3 a = vec3(nearP) / nearP.w, b = vec3(farP) / farP.w;
        Ray ray{ a, glm::normalize(b - a) };
        app.Select(SceneRenderer::Pick(app.scene, ray));
    }

    // Overlay text
    ImGui::SetCursorScreenPos(ImVec2(imagePos.x + 8, imagePos.y + 6));
    ImGui::TextDisabled("%s  |  %zu bricks", app.IsPlaying() ? "PLAYING (changes are temporary)" : "Scene",
                        app.scene.BrickCount());
    ImGui::End();
}

} // namespace BE
