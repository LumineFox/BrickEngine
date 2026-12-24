// Game window: what the player sees, through the scene's main Camera.
#include "Project/Quality.h"
#include "EditorApp.h"
#include "Rendering/SceneRenderer.h"
#include "Core/Input.h"
#include "Core/Log.h"
#include "UIRenderer.h"
#include "Graphics/GL.h"
#include "imgui.h"
#include <algorithm>
#include <string>

namespace BE {

void GameViewPanel::Draw(EditorApp& app)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    bool visible;
    if (app.playerMode) {              // a built game: the picture fills the whole window
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        visible = ImGui::Begin("Game", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking);
        ImGui::PopStyleVar(2);
    } else {
        visible = ImGui::Begin("Game", &app.showGame);
    }
    ImGui::PopStyleVar();
    m_focused = visible && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
    m_hovered = visible && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    if (!visible) { ImGui::End(); return; }

    ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 4 || size.y < 4) { ImGui::End(); return; }
    ImVec2 pos = ImGui::GetCursorScreenPos();

    // What's shown: the main scene, or a full-screen Window Popup on top of it (the game under it is paused)
    PopupWindows::ScreenView popup = app.popups.TopScreen();
    Scene& scene = popup.scene ? *popup.scene : app.scene;
    ICameraSource* cam = popup.scene ? popup.camera : SceneRenderer::FindMainCamera(app.scene);
    const bool drawUI = popup.scene ? popup.showUI : true;
    Scene* activeBefore = Scene::SetActive(&scene);          // UI callbacks below run "inside" that scene
    struct RestoreActive { Scene* s; ~RestoreActive() { Scene::SetActive(s); } } restoreActive{ activeBefore };
    if (popup.ownScene) {                                    // its world-space UI + stream cameras
        UIRender::UpdateWorldTextures(scene);
        SceneRenderer::RenderStreamCameras(scene, ImGui::GetTime(), true);
    }
    if (!cam && !popup.scene) {
        ImGui::SetCursorPos(ImVec2(size.x * 0.5f - 120, size.y * 0.5f));
        ImGui::TextDisabled("No camera in the scene.  Brick > Camera");
        if (app.playerMode) {          // a built game has no Console (phones not even a terminal): show what went wrong
            std::vector<LogEntry> entries = Log::GetEntries();
            int shown = 0;
            ImGui::SetCursorPos(ImVec2(12, 12));
            ImGui::PushTextWrapPos(size.x - 12);
            for (auto it = entries.rbegin(); it != entries.rend() && shown < 12; ++it)
                if (it->level != LogLevel::Info) { ImGui::TextColored(it->level == LogLevel::Error ? ImVec4(1, 0.45f, 0.4f, 1) : ImVec4(1, 0.8f, 0.3f, 1), "%s", it->message.c_str()); ++shown; }
            ImGui::PopTextWrapPos();
        }
        ImGui::End();
        return;
    }

    // The camera's Resolution (0 = fit the window) and Frame Rate (0 = every frame).
    // A popup scene without a camera (e.g. a menu that's only UI) gets a plain dark background.
    int resW = cam && cam->ResolutionWidth()  > 0 ? cam->ResolutionWidth()  : (int)size.x;
    int resH = cam && cam->ResolutionHeight() > 0 ? cam->ResolutionHeight() : (int)size.y;
    // A game's Render Scale (Settings.json): draw fewer pixels and stretch them to the window
    if (app.playerMode && !(cam && cam->ResolutionWidth() > 0)) {
        float rs = Quality::Get().renderScale;
        if (rs < 0.999f) { resW = std::max(16, (int)(resW * rs)); resH = std::max(16, (int)(resH * rs)); }
    }
    float fps = cam ? cam->FrameRate() : 0.0f;
    double now = ImGui::GetTime();
    bool sizeChanged = m_fb.Width() != resW || m_fb.Height() != resH;
    // A headset is showing the game: the VR Rig drew the eyes this frame - show the left one instead of drawing the
    // scene a third time (the window then costs almost nothing, and the headset gets the GPU)
    unsigned int mirrorTex = 0;
    int mirrorW = 0, mirrorH = 0;
    bool mirror = !popup.scene && app.IsPlaying() && SceneRenderer::TakeMirror(mirrorTex, mirrorW, mirrorH);
    if (mirror) {                                            // the eye, cut to the window's shape (nothing stretched), into our picture
        m_fb.Resize(resW, resH);
        float viewAspect = (float)resW / (float)resH, eyeAspect = (float)mirrorW / (float)mirrorH;
        int x0 = 0, y0 = 0, x1 = mirrorW, y1 = mirrorH;
        if (eyeAspect > viewAspect) { int w = (int)((float)mirrorH * viewAspect); x0 = (mirrorW - w) / 2; x1 = x0 + w; }
        else                        { int h = (int)((float)mirrorW / viewAspect); y0 = (mirrorH - h) / 2; y1 = y0 + h; }
        static GLuint readFbo = 0;
        if (!readFbo) glGenFramebuffers(1, &readFbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mirrorTex, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fb.Handle());
        glBlitFramebuffer(x0, y0, x1, y1, 0, 0, resW, resH, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        m_lastRender = now;
        ImGuiIO& io = ImGui::GetIO();
        Framebuffer::BindDefault((int)(io.DisplaySize.x * io.DisplayFramebufferScale.x),
                                 (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
    } else if (fps <= 0.0f || now - m_lastRender >= 1.0 / fps || sizeChanged) {
        m_lastRender = now;
        m_fb.Resize(resW, resH);
        m_fb.Bind();
        if (cam) {
            CameraView cv = cam->GetCameraView((float)resW / (float)resH);
            RenderView rv;
            rv.view = cv.view;
            rv.projection = cv.projection;
            rv.cameraPosition = cv.position;
            rv.clearColor = cv.clearColor;
            rv.drawSky = cv.drawSky;
            rv.time = scene.Time();
            rv.target = &m_fb;
            SceneRenderer::Render(scene, rv);
        } else {
            glClearColor(0.06f, 0.06f, 0.07f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        ImGuiIO& io = ImGui::GetIO();
        Framebuffer::BindDefault((int)(io.DisplaySize.x * io.DisplayFramebufferScale.x),
                                 (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y));
    }

    // Fit the picture in the window, keeping its shape (black bars if needed)
    float scale = std::min(size.x / (float)resW, size.y / (float)resH);
    ImVec2 shown((float)resW * scale, (float)resH * scale);
    ImVec2 offset((size.x - shown.x) * 0.5f, (size.y - shown.y) * 0.5f);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(0, 0, 0, 255));
    ImGui::SetCursorScreenPos(ImVec2(pos.x + offset.x, pos.y + offset.y));
    ImVec2 imageMin(pos.x + offset.x, pos.y + offset.y);
    ImGui::Image((ImTextureID)(intptr_t)m_fb.ColorTexture(), shown, ImVec2(0, 1), ImVec2(1, 0));
    bool imageHovered = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) ImGui::SetWindowFocus();

    // ---- UI layers: screen layers over the picture ----
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        vec2 gameSize((float)resW, (float)resH);
        dl->PushClipRect(imageMin, ImVec2(imageMin.x + shown.x, imageMin.y + shown.y), true);
        for (UILayer* l : scene.UI().ScreenLayersInDrawOrder()) {
            if (!l->visible || !drawUI) continue;
            float s = l->ScreenScale(gameSize);
            l->Layout(gameSize / s);
            UIRender::DrawLayer(dl, *l, imageMin, s * scale);
        }
        if (!app.IsPlaying()) {
            app.uiLayers.GameViewEdit(app, imageMin, scale, gameSize, imageHovered);
        } else if (drawUI) {
            // Play mode: the mouse on every layer it touches (screen layers + world layers it points at)
            std::vector<UILayerPointer> pointers;
            ImVec2 m = ImGui::GetMousePos();
            vec2 gamePx((m.x - imageMin.x) / scale, (m.y - imageMin.y) / scale);
            bool down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
            if (imageHovered || down) {
                for (UILayer* l : scene.UI().ScreenLayersInDrawOrder())
                    if (l->visible) pointers.push_back({ l, gamePx / l->ScreenScale(gameSize), 0.0f });
            }
            if (cam && (imageHovered || down)) {
                CameraView cv = cam->GetCameraView((float)resW / (float)resH);
                vec2 ndc(gamePx.x / (float)resW * 2.0f - 1.0f, 1.0f - gamePx.y / (float)resH * 2.0f);
                mat4 inv = glm::inverse(cv.projection * cv.view);
                vec4 n = inv * vec4(ndc, -1.0f, 1.0f), f = inv * vec4(ndc, 1.0f, 1.0f);
                vec3 nearP = vec3(n) / n.w, farP = vec3(f) / f.w;
                Ray ray{ nearP, glm::normalize(farP - nearP) };
                for (auto& lp : scene.UI().layers) {
                    UILayer* l = lp.get();
                    if (!l->IsWorld() || !l->visible || !l->clickable) continue;
                    UILayerPointer p{ l, vec2(0.0f), 0.0f };
                    if (l->RayToCanvas(scene, cv.position, ray, p.point, p.distance)) { l->Layout(l->canvasSize); pointers.push_back(p); }
                }
            }
            scene.UI().UpdatePointer(pointers, down);   // a press only counts on an element under the mouse
        }
        dl->PopClipRect();
    }
    if (cam && (cam->ResolutionWidth() > 0 || fps > 0.0f) && !app.playerMode) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 8, pos.y + size.y - ImGui::GetTextLineHeightWithSpacing() - 4));
        ImGui::TextDisabled("%dx%d%s", resW, resH, fps > 0.0f ? (" @ " + std::to_string((int)fps) + " fps").c_str() : "");
    }

    ImVec2 m = ImGui::GetMousePos();
    if (!Input::CursorLocked())                     // (locked: the game reads the mouse itself - FeedGameInput)
    Input::SetMousePosition(vec2((m.x - pos.x - offset.x) / scale, (m.y - pos.y - offset.y) / scale));   // in game pixels
    Input::SetViewSize(vec2((float)resW, (float)resH));

    if (app.IsPlaying() && !app.playerMode) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 8, pos.y + 6));
        if (m_focused) ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.5f, 1.0f), "Game has keyboard focus");
        else           ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Click here to give the game keyboard input");
        if (popup.scene)
            ImGui::TextColored(ImVec4(0.6f, 0.8f, 1.0f, 1.0f), "Full-screen Window Popup - the game under it is paused%s",
                               popup.canClose ? " (Escape closes it)" : "");
    }
    // A message from the game's launcher (e.g. "this computer can't sandbox the game"), until OK is pressed
    if (app.playerMode && !app.startupNotice.empty()) {
        float w = std::min(size.x - 32.0f, 560.0f);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + (size.x - w) * 0.5f, pos.y + 16));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.10f, 0.06f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 0.75f, 0.3f, 1.0f));
        ImGui::BeginChild("##launcherNotice", ImVec2(w, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "%s", app.startupNotice.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("OK")) app.startupNotice.clear();
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
    }
    ImGui::End();
}

} // namespace BE
