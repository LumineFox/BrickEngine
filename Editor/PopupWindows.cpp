#include "PopupWindows.h"
#include "EditorApp.h"
#include "UIRenderer.h"
#include "Scene/SceneSerializer.h"
#include "Rendering/SceneRenderer.h"
#include "Platform/Platform.h"
#include "Platform/WindowIcon.h"
#include "Project/ProjectSettings.h"
#include "Graphics/GL.h"
#include "Graphics/VulkanGL.h"
#include "Core/Log.h"
#include "Core/Input.h"
#include "imgui.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <algorithm>

namespace BE {

PopupWindows::~PopupWindows() { CloseAll(); }

// glFlush isn't in the engine's OpenGL loader: fetch it once. Needed so the popup window's
// context sees the finished picture (OpenGL only promises that between contexts after a flush).
static void FlushGL()
{
    using FlushFn = void (*)();
    static FlushFn fn = (FlushFn)glfwGetProcAddress("glFlush");
    if (fn) fn();
}

static ICameraSource* CameraFor(Scene& scene, uint64_t cameraBrick)
{
    if (cameraBrick)
        if (Brick* b = scene.Find(cameraBrick))
            for (auto& c : b->GetComponents())
                if (auto* cam = dynamic_cast<ICameraSource*>(c.get())) return cam;
    return SceneRenderer::FindMainCamera(scene);
}

bool PopupWindows::SourceAlive(EditorApp& app, const Popup& p) const
{
    Brick* b = app.scene.Find(p.ownerBrick);
    if (!b) return false;
    for (auto& c : b->GetComponents())
        if (dynamic_cast<IWindowPopup*>(c.get()) == p.source) return true;
    return false;
}

// The desktop window. OpenGL: same version as the editor, sharing its textures.
// Vulkan: a plain window - the renderer shows the picture in it (VulkanGL::PresentTexture).
static GLFWwindow* MakeWindow(const PopupWindowDesc& d, unsigned int& blitFbo)
{
    const bool vulkan = VulkanGL::Active();
    GLFWwindow* main = vulkan ? nullptr : glfwGetCurrentContext();
    glfwDefaultWindowHints();
    if (vulkan) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    } else {
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, glfwGetWindowAttrib(main, GLFW_CONTEXT_VERSION_MAJOR));
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, glfwGetWindowAttrib(main, GLFW_CONTEXT_VERSION_MINOR));
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    }
    glfwWindowHint(GLFW_RESIZABLE, d.resizable ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING, d.alwaysOnTop ? GLFW_TRUE : GLFW_FALSE);
    Platform::ApplyWindowHints(ProjectSettings::Get());       // app id "brick-editor": taskbar icon, window rules
    GLFWwindow* w = glfwCreateWindow(std::max(64, d.width), std::max(64, d.height), d.title.c_str(), nullptr, main);
    if (!w) return nullptr;
#if (GLFW_VERSION_MAJOR > 3) || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
    if (glfwGetPlatform() != GLFW_PLATFORM_WAYLAND)
#endif
    {
        GLFWimage images[WindowIcon::kCount];
        for (int i = 0; i < WindowIcon::kCount; ++i) {
            images[i].width = images[i].height = WindowIcon::kImages[i].size;
            images[i].pixels = const_cast<unsigned char*>(WindowIcon::kImages[i].rgba);
        }
        glfwSetWindowIcon(w, WindowIcon::kCount, images);
    }
    if (!vulkan) {
        glfwMakeContextCurrent(w);
        glfwSwapInterval(0);                                   // never make the editor wait for this window
        glGenFramebuffers(1, &blitFbo);
        glfwMakeContextCurrent(main);
    }
    return w;
}

void PopupWindows::Open(EditorApp& app, IWindowPopup* source, Brick* owner)
{
    PopupWindowDesc d = source->PopupDesc();
    auto p = std::make_unique<Popup>();
    p->source = source;
    p->ownerBrick = owner->id;
    p->desc = d;

    // its own scene, or the same one through another camera
    if (!d.scenePath.empty()) {
        p->scene = std::make_unique<Scene>();
        if (!SceneSerializer::LoadFromFile(*p->scene, d.scenePath)) {
            Log::Error("Window Popup on '%s': can't open the scene %s", owner->name.c_str(), d.scenePath.c_str());
            source->OnPopupState(false, nullptr);
            return;
        }
        Scene& s = *p->scene;                     // same physics / memory settings as the main scene
        s.gravity = app.scene.gravity;
        s.fixedTimestep = app.scene.fixedTimestep;
        s.maxFixedStepsPerFrame = app.scene.maxFixedStepsPerFrame;
        s.destroyMode = app.scene.destroyMode;
        s.incrementalBudget = app.scene.incrementalBudget;
    }
    p->view = p->scene ? p->scene.get() : &app.scene;

    // full screen (Project Settings, always on Android): the Game view shows it - no window to make
    p->screen = ProjectSettings::Get().PopupsFullScreen();
    if (!p->screen) {
        p->window = MakeWindow(d, p->blitFbo);
        if (!p->window) {
            Log::Warn("Window Popup on '%s': no second window could be made - showing it full screen instead", owner->name.c_str());
            p->screen = true;
        }
    }

    if (p->scene) {                                            // plays next to the main scene
        Scene* before = Scene::SetActive(p->scene.get());
        p->scene->BeginPlay();
        Scene::SetActive(before);
    }
    Log::Info("Window Popup '%s' opened%s%s", d.title.c_str(), d.scenePath.empty() ? "" : (" (" + d.scenePath + ")").c_str(),
              p->screen ? " - full screen, the game under it is paused" : "");
    Popup* raw = p.get();
    m_popups.push_back(std::move(p));
    source->OnPopupState(true, raw->view);
}

void PopupWindows::Close(Popup& p, bool notify)
{
    if (p.scene) {
        Scene* before = Scene::SetActive(p.scene.get());
        p.scene->EndPlay();
        Scene::SetActive(before == p.scene.get() ? nullptr : before);
        UIRender::ForgetScene(p.scene.get());
        p.scene.reset();                                        // its bricks + components go away now
    }
    if (p.window) {
        if (VulkanGL::Active()) {
            VulkanGL::ForgetWindow(p.window);                  // its swapchain goes before the window does
        } else {
            GLFWwindow* main = glfwGetCurrentContext();
            glfwMakeContextCurrent(p.window);
            if (p.blitFbo) glDeleteFramebuffers(1, &p.blitFbo);
            glfwMakeContextCurrent(main);
        }
        glfwDestroyWindow(p.window);
        p.window = nullptr;
    }
    if (notify && p.source) p.source->OnPopupState(false, nullptr);
    p.source = nullptr;
}

void PopupWindows::CloseAll()
{
    for (auto& p : m_popups) Close(*p, false);    // components are notified by their own OnDestroy / Stop
    m_popups.clear();
}

int PopupWindows::TopScreenIndex() const
{
    for (int i = (int)m_popups.size() - 1; i >= 0; --i)
        if (m_popups[i]->screen) return i;
    return -1;
}

bool PopupWindows::Covering() const { return TopScreenIndex() >= 0; }

PopupWindows::ScreenView PopupWindows::TopScreen() const
{
    ScreenView v;
    int i = TopScreenIndex();
    if (i < 0) return v;
    const Popup& p = *m_popups[i];
    v.scene = p.view;
    v.ownScene = p.scene != nullptr;
    v.camera = CameraFor(*p.view, p.scene ? 0 : p.desc.cameraBrick);
    v.showUI = p.scene && p.desc.showUI;
    v.canClose = p.desc.canClose;
    return v;
}

GLFWwindow* PopupWindows::FocusedWindow() const
{
    for (auto& p : m_popups)
        if (p->window && glfwGetWindowAttrib(p->window, GLFW_FOCUSED)) return p->window;
    return nullptr;
}

// The mouse in the popup window -> its scene's UI (buttons, sliders ... screen + world layers)
void PopupWindows::FeedMouse(Popup& p)
{
    if (!p.scene || !p.desc.showUI || !p.window) return;
    int ww = 0, wh = 0, fw = 0, fh = 0;
    glfwGetWindowSize(p.window, &ww, &wh);
    glfwGetFramebufferSize(p.window, &fw, &fh);
    if (ww <= 0 || wh <= 0 || fw <= 0 || fh <= 0) return;
    double cx = 0, cy = 0;
    glfwGetCursorPos(p.window, &cx, &cy);
    vec2 px((float)cx * (float)fw / (float)ww, (float)cy * (float)fh / (float)wh);   // window -> picture pixels
    vec2 view((float)fw, (float)fh);
    bool hovered = glfwGetWindowAttrib(p.window, GLFW_HOVERED) != 0;
    bool down = glfwGetMouseButton(p.window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;

    Scene& s = *p.scene;
    std::vector<UILayerPointer> pointers;
    if (hovered || down) {
        for (UILayer* l : s.UI().ScreenLayersInDrawOrder())
            if (l->visible) { float k = l->ScreenScale(view); l->Layout(view / k); pointers.push_back({ l, px / k, 0.0f }); }
        if (ICameraSource* cam = CameraFor(s, 0)) {
            CameraView cv = cam->GetCameraView(view.x / view.y);
            vec2 ndc(px.x / view.x * 2.0f - 1.0f, 1.0f - px.y / view.y * 2.0f);
            mat4 inv = glm::inverse(cv.projection * cv.view);
            vec4 n = inv * vec4(ndc, -1.0f, 1.0f), f = inv * vec4(ndc, 1.0f, 1.0f);
            vec3 nearP = vec3(n) / n.w, farP = vec3(f) / f.w;
            Ray ray{ nearP, glm::normalize(farP - nearP) };
            for (auto& lp : s.UI().layers) {
                UILayer* l = lp.get();
                if (!l->IsWorld() || !l->visible || !l->clickable) continue;
                UILayerPointer hit{ l, vec2(0.0f), 0.0f };
                if (l->RayToCanvas(s, cv.position, ray, hit.point, hit.distance)) { l->Layout(l->canvasSize); pointers.push_back(hit); }
            }
        }
    }
    Scene* before = Scene::SetActive(&s);              // UI callbacks run "inside" the popup's scene
    s.UI().UpdatePointer(pointers, down);
    Scene::SetActive(before);
}

void PopupWindows::Update(EditorApp& app, float dt)
{
    if (!app.IsPlaying()) { if (!m_popups.empty()) CloseAll(); return; }

    // 1) the components ask: open / close (the popup components are found again only when the scene changes)
    if (m_sourcesVersion != app.scene.StructureVersion()) {
        m_sources.clear();
        for (Brick* b : app.scene.AllBricksCached())
            for (auto& c : b->GetComponents())
                if (auto* src = dynamic_cast<IWindowPopup*>(c.get())) m_sources.push_back({ src, c.get(), b });
        m_sourcesVersion = app.scene.StructureVersion();
    }
    std::vector<std::pair<IWindowPopup*, Brick*>> wanted;
    for (const Source& s : m_sources)
        if (s.brick->IsActiveInHierarchy() && s.component->enabled && s.popup->WantsOpen()) wanted.push_back({ s.popup, s.brick });
    // Back (phone) / Escape closes the full-screen popup on top, like a window's X button
    int top = TopScreenIndex();
    bool back = top >= 0 && Input::GetKeyDown(Key::Escape) && m_popups[top]->desc.canClose;
    const Popup* backClosed = back ? m_popups[top].get() : nullptr;
    for (auto it = m_popups.begin(); it != m_popups.end();) {
        Popup& p = **it;
        bool alive = SourceAlive(app, p);
        bool stillWanted = alive && std::any_of(wanted.begin(), wanted.end(), [&](auto& w) { return w.first == p.source; });
        bool xPressed = (p.window && glfwWindowShouldClose(p.window)) || &p == backClosed;
        if (xPressed && !p.desc.canClose) { glfwSetWindowShouldClose(p.window, GLFW_FALSE); xPressed = false; }
        if (!stillWanted || xPressed) {
            Close(p, alive);
            it = m_popups.erase(it);
        } else ++it;
    }
    for (auto& [src, b] : wanted)                       // (WantsOpen again: closing one above just said no)
        if (src->WantsOpen() && std::none_of(m_popups.begin(), m_popups.end(), [&](auto& p) { return p->source == src; }))
            Open(app, src, b);

    // 2) play their scenes (paused together with the main scene). A full-screen popup pauses everything
    //    opened before it; that Escape press was only for closing (nothing else sees it this frame).
    if (backClosed) return;
    top = TopScreenIndex();
    for (int i = std::max(top, 0); i < (int)m_popups.size(); ++i) {
        auto& p = m_popups[i];
        FeedMouse(*p);
        if (p->scene && !app.scene.IsPaused()) {
            Scene* before = Scene::SetActive(p->scene.get());
            p->scene->Tick(dt);
            Scene::SetActive(before);
        }
    }
}

void PopupWindows::Render(EditorApp& app)
{
    (void)app;
    if (m_popups.empty()) return;
    const bool vulkan = VulkanGL::Active();
    GLFWwindow* main = vulkan ? nullptr : glfwGetCurrentContext();
    for (auto& pp : m_popups) {
        Popup& p = *pp;
        if (p.screen) continue;                                 // full screen: the Game view draws it
        int fw = 0, fh = 0;
        glfwGetFramebufferSize(p.window, &fw, &fh);
        if (fw <= 0 || fh <= 0) continue;                       // minimized
        Scene& s = *p.view;
        Scene* before = Scene::SetActive(&s);

        if (p.scene) {                                          // its own scene's layer textures + stream cameras
            UIRender::UpdateWorldTextures(s);
            SceneRenderer::RenderStreamCameras(s, ImGui::GetTime(), true);
        }
        p.fb.Resize(fw, fh);
        p.fb.Bind();
        if (ICameraSource* cam = CameraFor(s, p.scene ? 0 : p.desc.cameraBrick)) {
            CameraView cv = cam->GetCameraView((float)fw / (float)fh);
            RenderView rv;
            rv.view = cv.view;
            rv.projection = cv.projection;
            rv.cameraPosition = cv.position;
            rv.clearColor = cv.clearColor;
            rv.drawSky = cv.drawSky;
            rv.time = s.Time();
            rv.target = &p.fb;
            SceneRenderer::Render(s, rv);
        } else {
            glClearColor(0.06f, 0.06f, 0.07f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        if (p.scene && p.desc.showUI) UIRender::RenderScreenLayersInto(p.fb, s);
        Scene::SetActive(before);
        if (vulkan) {                                           // shown with the editor's frame
            VulkanGL::PresentTexture(p.window, p.fb.ColorTexture());
            continue;
        }
        FlushGL();                                              // the other context reads the picture next

        // copy the picture into the popup window
        glfwMakeContextCurrent(p.window);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, p.blitFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, p.fb.ColorTexture(), 0);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glDrawBuffer(GL_BACK);
        glViewport(0, 0, fw, fh);
        glBlitFramebuffer(0, 0, p.fb.Width(), p.fb.Height(), 0, 0, fw, fh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glfwSwapBuffers(p.window);
        glfwMakeContextCurrent(main);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace BE
