#include "EditorApp.h"
#include "Docs.h"
#include "Templates.h"
#include "Core/Files.h"
#include "VulkanTestWindow.h"
#include "Rendering/RenderHooks.h"
#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include "Platform/Platform.h"
#include "Graphics/Assets.h"
#include "Graphics/Shader.h"
#include "Graphics/GraphicsDevice.h"
#include "Rendering/SceneRenderer.h"
#include "Core/Input.h"
#include "Core/Log.h"
#include "Audio/Audio.h"
#include "Media/Media.h"
#include "Graphics/StreamTexture.h"
#include "UIRenderer.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "imgui.h"
#include "imgui_internal.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <cctype>

namespace fs = std::filesystem;

namespace BE {

static const size_t kMaxUndo = 64;

// =============================================================================
//  Lifetime
// =============================================================================
bool EditorApp::Init()
{
    if (playerMode) {                  // a built game: code from the archive, start scene, play
        UIRender::Init();
        ApplySettingsToScene();
        if (!module.LoadFromArchive()) Log::Error("The game's code couldn't be loaded - it runs without its components.");
        const std::string& start = ProjectSettings::Get().startScene;
        if (!Files::Exists(start) || !SceneSerializer::LoadFromFile(scene, start)) {
            Log::Error("Start scene %s isn't in the game archive (Project Settings > General > Start Scene).", start.c_str());
            NewScene();
        }
        sceneDirty = false;
        scene.BeginPlay();
        return true;
    }
    UIRender::Init();                  // world-space UI layers get drawn inside the 3D views
    LoadEditorState();
    ApplySettingsToScene();

    // Load the project's compiled code, or compile it first.
    if (module.BuildIsStale()) {
        Log::Info("Project code needs compiling (first open, or files changed while the editor was closed).");
        Recompile();
    } else {
        module.Load();
    }
    module.SourcesChanged();   // remember the current state of the source files

    // Open the last scene, else the start scene, else a fresh one
    std::string lastScene;
    std::ifstream f("tmp/EditorState.json");
    if (f) { try { Json j = Json::parse(f); lastScene = j.value("lastScene", ""); } catch (...) {} }
    std::error_code ec;
    if (!lastScene.empty() && fs::exists(lastScene, ec))                         OpenScene(lastScene);
    else if (Files::Exists(ProjectSettings::Get().startScene))                  OpenScene(ProjectSettings::Get().startScene);
    else                                                                         NewScene();
    return true;
}

void EditorApp::Shutdown()
{
    if (playerMode) { if (IsPlaying()) scene.EndPlay(); popups.CloseAll(); }
    else if (IsPlaying()) Stop();
    if (!playerMode) SaveEditorState();
    UIRender::Shutdown();
    scene.Clear();     // destroy components before their code is unloaded
    module.Unload();
}

void EditorApp::RequestRestart()
{
    m_restart = true;
    RequestQuit();
}

void EditorApp::RequestQuit()
{
    if (playerMode) { m_quit = true; return; }     // a game: nothing to save here (games save their own data)
    if (IsPlaying()) Stop();
    if (sceneDirty) { m_pendingQuit = true; m_askSaveOpen = true; }
    else m_quit = true;
}

std::string EditorApp::WindowTitle() const
{
    std::string t = "Brick Engine - " + Project::Name() + " - " + (scene.path.empty() ? "Untitled" : fs::path(scene.path).filename().string());
    if (sceneDirty) t += "*";
    if (IsPlaying()) t += scene.IsPaused() ? "  [Paused]" : "  [Playing]";
    return t;
}

void EditorApp::ApplySettingsToScene()
{
    const ProjectSettings& s = ProjectSettings::Get();
    scene.gravity = s.gravity;
    scene.fixedTimestep = std::max(0.001f, s.fixedTimestep);
    scene.maxFixedStepsPerFrame = std::max(1, s.maxFixedSteps);
    scene.destroyMode = (DestroyMode)std::clamp(s.destroyMode, 0, 2);
    scene.incrementalBudget = std::max(1, s.incrementalBudget);
}

// =============================================================================
//  Frame
// =============================================================================
void EditorApp::Frame(float dt)
{
    if (playerMode) { PlayerFrame(dt); return; }
    fps = fps * 0.95f + (dt > 0.0f ? 1.0f / dt : 0.0f) * 0.05f;
    std::fflush(stdout);   // printf text without a newline still reaches the Logs panel

    HandleShortcuts();
    FeedGameInput();
    SetEditorSelection(Selected());                              // particle previews follow the selection
    if (IsPlaying() && !popups.Covering()) { ApplySettingsToScene(); scene.Tick(dt); }   // (paused under a full-screen popup)
    popups.Update(*this, dt);                                   // Window Popups: their windows + scenes
    Audio::SetPaused(IsPlaying() && scene.IsPaused());          // paused game = paused sound
    UpdateProjectCode(dt);

    // Tint the editor while playing (so you notice that edits won't be kept)
    int pushed = 0;
    if (IsPlaying()) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.17f, 0.15f, 0.20f, 1.0f)); ++pushed;
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.35f, 0.22f, 0.45f, 1.0f)); ++pushed;
    }

    // Cameras that stream into .stex files render first, so every view shows the newest picture
    UIRender::UpdateWorldTextures(scene);      // world-space UI layers -> their textures (used by every 3D view)
    SceneRenderer::RenderStreamCameras(scene, ImGui::GetTime(), IsPlaying());

    DrawDockSpace();
    if (showHierarchy) hierarchy.Draw(*this);
    if (showUILayers)  uiLayers.Draw(*this);   // after the Foundation Explorer: its tab sits to the right
    if (showInspector) inspector.Draw(*this);
    if (showScene)     sceneView.Draw(*this, dt);
    if (showGame)      gameView.Draw(*this);
    if (showConsole)   console.Draw(*this);   // Logs first so its tab sits left of Project
    if (showProject)   project.Draw(*this);
    if (showCode)      codeViewer.Draw(*this);
    if (showSceneSettings) sceneSettings.Draw(*this);
    if (showAnimation) animationPanel.Draw(*this);
    if (showSettings)  settingsWindow.Draw(*this, &showSettings);
    if (showBuild)     buildWindow.Draw(*this, &showBuild);
    if (showDemo)      ImGui::ShowDemoWindow(&showDemo);
    DrawModals();
    popups.Render(*this);                                       // draw each Window Popup into its own window
    if (m_moveAnimationToBottom > 0) {
        // Layout saved by an older version (Animation Controller in the middle): put that one tab into
        // the bottom dock, next to Logs / Project. The rest of the saved layout stays as it is.
        ImGuiWindow* logs = ImGui::FindWindowByName("Logs");
        if (logs && logs->DockId != 0) {
            ImGui::DockBuilderDockWindow("Animation Controller", logs->DockId);
            m_moveAnimationToBottom = 0;
        } else {
            --m_moveAnimationToBottom;   // Logs closed or floating: leave the layout alone
        }
    }
    if (m_dockUILayers > 0) {
        // Layout saved before the UI system existed: put the UI Layers tab next to the Foundation Explorer
        ImGuiWindow* explorer = ImGui::FindWindowByName("Foundation Explorer");
        if (explorer && explorer->DockId != 0) {
            ImGui::DockBuilderDockWindow("UI Layers", explorer->DockId);
            m_dockUILayers = -2;                    // then bring the Foundation Explorer tab back to the front
        } else {
            --m_dockUILayers;
        }
    } else if (m_dockUILayers < 0) {
        ImGui::SetWindowFocus("Foundation Explorer");
        ++m_dockUILayers;
    }
    if (m_focusDefaultTabs > 0) {   // default tabs in front: Logs (bottom), then Scene (middle)
        // one focus per frame - the last focused window of a frame is the one that counts
        ImGui::SetWindowFocus(m_focusDefaultTabs > 2 ? "Logs" : "Scene");
        --m_focusDefaultTabs;
    }

    ImGui::PopStyleColor(pushed);

    // Scene changes requested by the UI happen here, after drawing
    auto deferred = std::move(m_deferred);
    m_deferred.clear();
    for (auto& fn : deferred) fn();

    if (setTitle && !playerMode) {                      // (only when it changes: each new title is a trip to the window system)
        std::string title = WindowTitle();
        if (title != m_lastTitle) { m_lastTitle = title; setTitle(title); }
    }
}

void EditorApp::FeedGameInput()
{
    Input::BeginFrame();
    if (IsPlaying())
        if (GLFWwindow* w = popups.FocusedWindow()) {             // a Window Popup has the keyboard
            auto key = [w](int k) { return glfwGetKey(w, k) == GLFW_PRESS; };
            for (int i = 0; i < 26; ++i) Input::SetKey((Key)((int)Key::A + i), key(GLFW_KEY_A + i));
            for (int i = 0; i < 10; ++i) Input::SetKey((Key)((int)Key::Num0 + i), key(GLFW_KEY_0 + i));
            Input::SetKey(Key::Space, key(GLFW_KEY_SPACE));         Input::SetKey(Key::Enter, key(GLFW_KEY_ENTER));
            Input::SetKey(Key::Escape, key(GLFW_KEY_ESCAPE));       Input::SetKey(Key::Tab, key(GLFW_KEY_TAB));
            Input::SetKey(Key::Backspace, key(GLFW_KEY_BACKSPACE)); Input::SetKey(Key::LeftShift, key(GLFW_KEY_LEFT_SHIFT));
            Input::SetKey(Key::LeftCtrl, key(GLFW_KEY_LEFT_CONTROL)); Input::SetKey(Key::LeftAlt, key(GLFW_KEY_LEFT_ALT));
            Input::SetKey(Key::Up, key(GLFW_KEY_UP));               Input::SetKey(Key::Down, key(GLFW_KEY_DOWN));
            Input::SetKey(Key::Left, key(GLFW_KEY_LEFT));           Input::SetKey(Key::Right, key(GLFW_KEY_RIGHT));
            for (int b = 0; b < 3; ++b) Input::SetMouseButton(b, glfwGetMouseButton(w, b) == GLFW_PRESS);
            return;
        }
    UpdateCursorLock();
    if (!IsPlaying() || (!playerMode && !gameView.HasFocus())) { Input::ReleaseAll(); return; }
    if (Input::CursorLocked())                                    // the mouse is the game's alone (the editor UI ignores it)
        if (GLFWwindow* w = (GLFWwindow*)ImGui::GetMainViewport()->PlatformHandle) {
            double x = 0.0, y = 0.0;
            glfwGetCursorPos(w, &x, &y);
            Input::SetMousePosition(vec2((float)x, (float)y));
        }
    for (int i = 0; i < 26; ++i) Input::SetKey((Key)((int)Key::A + i), ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_A + i)));
    for (int i = 0; i < 10; ++i) Input::SetKey((Key)((int)Key::Num0 + i), ImGui::IsKeyDown((ImGuiKey)(ImGuiKey_0 + i)));
    Input::SetKey(Key::Space,     ImGui::IsKeyDown(ImGuiKey_Space));
    Input::SetKey(Key::Enter,     ImGui::IsKeyDown(ImGuiKey_Enter));
    Input::SetKey(Key::Escape,    ImGui::IsKeyDown(ImGuiKey_Escape));
    Input::SetKey(Key::Tab,       ImGui::IsKeyDown(ImGuiKey_Tab));
    Input::SetKey(Key::Backspace, ImGui::IsKeyDown(ImGuiKey_Backspace));
    Input::SetKey(Key::LeftShift, ImGui::IsKeyDown(ImGuiKey_LeftShift));
    Input::SetKey(Key::LeftCtrl,  ImGui::IsKeyDown(ImGuiKey_LeftCtrl));
    Input::SetKey(Key::LeftAlt,   ImGui::IsKeyDown(ImGuiKey_LeftAlt));
    Input::SetKey(Key::Up,        ImGui::IsKeyDown(ImGuiKey_UpArrow));
    Input::SetKey(Key::Down,      ImGui::IsKeyDown(ImGuiKey_DownArrow));
    Input::SetKey(Key::Left,      ImGui::IsKeyDown(ImGuiKey_LeftArrow));
    Input::SetKey(Key::Right,     ImGui::IsKeyDown(ImGuiKey_RightArrow));
    GLFWwindow* main = (GLFWwindow*)ImGui::GetMainViewport()->PlatformHandle;
    for (int b = 0; b < 3; ++b)
        Input::SetMouseButton(b, Input::CursorLocked() && main ? glfwGetMouseButton(main, b) == GLFW_PRESS : ImGui::IsMouseDown(b));
}

// Input::LockCursor: hidden and held in the middle while the game has input. A left click in the game takes it (and
// hides it); Escape, or the window losing focus, lets it go - then it takes a click again, so moving the mouse over
// the window (focus follows the mouse on some desktops) never grabs it. That click only takes the cursor: the game
// doesn't see it (Input). While it's locked the editor's UI ignores the mouse (a click can't land on another panel).
void EditorApp::UpdateCursorLock()
{
    bool locked = Input::CursorLocked();
    bool wanted = Input::CursorLockWanted() && IsPlaying();
    if (!locked && !wanted) { m_cursorLetGo = false; return; }   // (most games: nothing to do, no window calls)
    GLFWwindow* w = (GLFWwindow*)ImGui::GetMainViewport()->PlatformHandle;
    if (!w) return;
    // (the window's focus from ImGui's own record - asking the window system each frame would wait on the X server)
    bool focused = !ImGui::GetIO().AppFocusLost;
    // a left click on the game (the whole window in a built game): only seen while the cursor is free (NoMouse when locked)
    bool clickOnGame = !locked && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && (playerMode || gameView.IsHovered());
    const char* why = nullptr;
    if (!wanted) m_cursorLetGo = false;
    // (a quick tap can press and let go between two frames: ImGui's queued key events see it, the key's state may not)
    else if (locked && (glfwGetKey(w, GLFW_KEY_ESCAPE) == GLFW_PRESS || ImGui::IsKeyPressed(ImGuiKey_Escape, false))) { m_cursorLetGo = true; why = "Escape"; }
    else if (locked && !focused) { m_cursorLetGo = true; why = "the window lost focus"; }
    else if (clickOnGame) { m_cursorLetGo = false; why = "click"; }
    // the game has the input: a built game - its window; the editor - the Game view (the click that lands on it focuses
    // it this same frame, so that click counts too)
    bool viewHasInput = playerMode || gameView.HasFocus() || clickOnGame;
    bool want = wanted && !popups.FocusedWindow() && !popups.Covering() && viewHasInput && focused && !m_cursorLetGo;
    if (want == locked) {
        // a click while it should be locked: make sure it's hidden and held (the desktop may have dropped the lock)
        if (locked && glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS && glfwGetInputMode(w, GLFW_CURSOR) != GLFW_CURSOR_DISABLED)
            glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        return;
    }
    glfwSetInputMode(w, GLFW_CURSOR, want ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (glfwRawMouseMotionSupported()) glfwSetInputMode(w, GLFW_RAW_MOUSE_MOTION, want ? GLFW_TRUE : GLFW_FALSE);
    ImGuiIO& io = ImGui::GetIO();
    if (want) io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
    else      io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    Input::SetCursorLocked(want);
    Log::Info(want ? "Cursor: locked and hidden (%s) - Escape frees it" : "Cursor: free (%s) - click the game to lock it again",
              why ? why : (want ? "the game started" : "the game doesn't want it"));
}

// =============================================================================
//  Project code: auto-recompile + hot reload
// =============================================================================
void EditorApp::Recompile()
{
    if (module.IsBuilding()) return;
    module.StartBuild();
}

void EditorApp::UpdateProjectCode(float dt)
{
    m_checkTimer += dt;
    if (m_checkTimer >= 1.0f) {
        m_checkTimer = 0.0f;
        Assets::CheckForChanges();                          // GLSL hot reload
        bool changed = module.SourcesChanged();
        if (changed && ProjectSettings::Get().autoRecompile && !module.IsBuilding()) {
            Log::Info("Code changed - recompiling.");
            Recompile();
        }
    }

    bool ok = false;
    std::string output;
    if (!module.PollFinished(ok, output)) return;

    // Show compiler errors/warnings in the Console (full output goes to the log file)
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.empty()) continue;
        if (line.find("error") != std::string::npos)        Log::Error("%s", line.c_str());
        else if (line.find("warning") != std::string::npos) Log::Warn("%s", line.c_str());
        else if (!ok)                                       Log::Info("%s", line.c_str());
    }
    if (!ok) {
        Log::Error("Compile failed - fix the errors above. %s",
                   module.IsLoaded() ? "The previous working code is still running." : "");
        for (const PendingScript& p : m_pendingScripts)
            Log::Warn("%s wasn't added to its brick - add it with Add Component > Scripts once it compiles.", p.type.c_str());
        m_pendingScripts.clear();
        return;
    }
    Log::Info("Compile succeeded.");
    if (IsPlaying()) { m_reloadAfterStop = true; Log::Info("New code will load when you stop Play mode."); }
    else ReloadModule();
}

void EditorApp::ReloadModule()
{
    // Keep the scene as JSON while the code is swapped, then rebuild it.
    std::string path = scene.path, name = scene.name;
    Json snapshot = SceneSerializer::SerializeScene(scene);
    scene.Clear();
    module.Unload();
    module.Load();
    SceneSerializer::DeserializeScene(scene, snapshot);
    scene.path = path;
    scene.name = name;
    AddPendingScripts();
}

void EditorApp::AddScriptWhenCompiled(uint64_t brickId, const std::string& type)
{
    m_pendingScripts.push_back({ brickId, type });
}

void EditorApp::AddPendingScripts()
{
    std::vector<PendingScript> waiting = std::move(m_pendingScripts);
    m_pendingScripts.clear();
    for (PendingScript& p : waiting) {
        if (!ComponentRegistry::Find(p.type)) {      // that compile started before the file was there: once more
            if (!p.retried) { p.retried = true; m_pendingScripts.push_back(p); Recompile(); }
            else Log::Warn("%s didn't show up after compiling - is REGISTER_COMPONENT still in it?", p.type.c_str());
            continue;
        }
        Brick* b = scene.Find(p.brick);
        if (!b) continue;
        RecordUndo();
        if (AddComponent(b, p.type)) Log::Info("Added %s to '%s'.", p.type.c_str(), b->name.c_str());
    }
}

// =============================================================================
//  Scenes
// =============================================================================
void EditorApp::NewScene()
{
    if (IsPlaying()) Stop();
    scene.Clear();
    scene.path.clear();
    scene.name = "Untitled";
    selectedId = 0;
    m_undo.clear(); m_redo.clear();

    Brick* cam = CreateBrick(Preset::Camera);
    cam->name = "Main Camera";
    cam->transform.position = vec3(0, 2, 8);
    cam->transform.rotation = vec3(-10, 0, 0);
    Brick* light = CreateBrick(Preset::DirectionalLight);
    light->transform.position = vec3(0, 5, 0);
    EnsureSceneSettings();                 // sky + ambient + fog for the new scene
    selectedId = 0;
    m_undo.clear();
    sceneDirty = false;
}

bool EditorApp::OpenScene(const std::string& path)
{
    if (IsPlaying()) Stop();
    if (!SceneSerializer::LoadFromFile(scene, path)) return false;
    scene.path = fs::path(path).generic_string();
    scene.name = fs::path(path).stem().string();
    selectedId = 0;
    m_undo.clear(); m_redo.clear();
    sceneDirty = false;
    SaveEditorState();
    return true;
}

void EditorApp::AskToOpenScene(const std::string& path)
{
    if (sceneDirty) { m_pendingOpenPath = path; m_askSaveOpen = true; }
    else OpenScene(path);
}

void EditorApp::SaveScene()
{
    if (IsPlaying()) { Log::Warn("Stop Play mode before saving (changes made while playing are not kept)."); return; }
    if (scene.path.empty()) { m_saveAsOpen = true; return; }
    if (SceneSerializer::SaveToFile(scene, scene.path)) sceneDirty = false;
}

void EditorApp::SaveSceneAs(const std::string& path)
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    scene.path = fs::path(path).generic_string();
    scene.name = fs::path(path).stem().string();
    if (SceneSerializer::SaveToFile(scene, scene.path)) sceneDirty = false;
    SaveEditorState();
}

// =============================================================================
//  Bricks
// =============================================================================
Component* EditorApp::AddComponent(Brick* b, const std::string& type, const Json& data)
{
    Component* c = b->AddComponent(type);
    if (!c) {
        if (!module.IsLoaded()) Log::Warn("'%s' lives in Plugins/, which isn't compiled yet.", type.c_str());
        return nullptr;
    }
    if (!data.empty()) {
        JsonReader reader(data);
        c->Reflect(reader);
        c->OnValidate();
    }
    for (const std::string& req : c->RequiredComponents()) {   // e.g. Skinmesh -> Skin Skeleton
        bool has = false;
        for (auto& other : b->GetComponents()) if (req == other->TypeName()) has = true;
        if (!has) b->AddComponent(req);
    }
    return c;
}

// ---- Box Person: a simple person made of boxes, ready to be rigged ----
// Every place it bends is its own (empty) brick - a joint: Hips, Spine, Neck, Head, Shoulders, Elbows, Hands,
// Hip joints, Knees, Feet. The boxes hang under the joints, so turning a joint moves everything below it, like
// a bone. Later, swap the boxes for a real model, or point a Skin Skeleton's bones at these joints.
// The boxes are hitboxes (Box Collider on the Hitbox layer): shots can tell a head from a foot. The person
// itself has a Character Controller (its environment collider: walls, steps, optional gravity).
// It stands on the brick's position, facing -Z (forward), 1.8 m tall.
// (Plugins/VR's VR Interaction Lab scene has the same layout - Templates/VRInteractionLab.)
struct BoxPersonPart { const char* name; int parent; vec3 pos; bool box; vec3 size; int color; };
static const std::vector<BoxPersonPart>& BoxPersonLayout()
{
    static const std::vector<BoxPersonPart> parts = {
        //  name                 parent  position (from the parent)      box   size                     colour
        { "Hips",                -1, { 0.0f, 0.95f, 0.0f },   false, {},                         0 },   // 0
        { "Pelvis",               0, { 0.0f, 0.0f, 0.0f },    true,  { 0.32f, 0.16f, 0.20f },    1 },
        { "Spine",                0, { 0.0f, 0.10f, 0.0f },   false, {},                         0 },   // 2
        { "Torso",                2, { 0.0f, 0.22f, 0.0f },   true,  { 0.38f, 0.44f, 0.22f },    0 },
        { "Neck",                 2, { 0.0f, 0.48f, 0.0f },   false, {},                         0 },   // 4
        { "Head",                 4, { 0.0f, 0.06f, 0.0f },   false, {},                         0 },   // 5
        { "Head Box",             5, { 0.0f, 0.11f, 0.0f },   true,  { 0.22f, 0.24f, 0.24f },    2 },
        { "Left Shoulder",        2, { -0.25f, 0.42f, 0.0f }, false, {},                         0 },   // 7
        { "Left Upper Arm",       7, { 0.0f, -0.14f, 0.0f },  true,  { 0.10f, 0.28f, 0.10f },    1 },
        { "Left Elbow",           7, { 0.0f, -0.28f, 0.0f },  false, {},                         0 },   // 9
        { "Left Forearm",         9, { 0.0f, -0.13f, 0.0f },  true,  { 0.09f, 0.26f, 0.09f },    1 },
        { "Left Hand",            9, { 0.0f, -0.27f, 0.0f },  false, {},                         0 },   // 11
        { "Left Hand Box",       11, { 0.0f, -0.06f, 0.0f },  true,  { 0.08f, 0.12f, 0.04f },    2 },
        { "Right Shoulder",       2, { 0.25f, 0.42f, 0.0f },  false, {},                         0 },   // 13
        { "Right Upper Arm",     13, { 0.0f, -0.14f, 0.0f },  true,  { 0.10f, 0.28f, 0.10f },    1 },
        { "Right Elbow",         13, { 0.0f, -0.28f, 0.0f },  false, {},                         0 },   // 15
        { "Right Forearm",       15, { 0.0f, -0.13f, 0.0f },  true,  { 0.09f, 0.26f, 0.09f },    1 },
        { "Right Hand",          15, { 0.0f, -0.27f, 0.0f },  false, {},                         0 },   // 17
        { "Right Hand Box",      17, { 0.0f, -0.06f, 0.0f },  true,  { 0.08f, 0.12f, 0.04f },    2 },
        { "Left Hip",             0, { -0.10f, -0.05f, 0.0f },false, {},                         0 },   // 19
        { "Left Thigh",          19, { 0.0f, -0.21f, 0.0f },  true,  { 0.14f, 0.42f, 0.14f },    3 },
        { "Left Knee",           19, { 0.0f, -0.42f, 0.0f },  false, {},                         0 },   // 21
        { "Left Shin",           21, { 0.0f, -0.20f, 0.0f },  true,  { 0.12f, 0.40f, 0.12f },    3 },
        { "Left Foot",           21, { 0.0f, -0.43f, 0.0f },  false, {},                         0 },   // 23
        { "Left Foot Box",       23, { 0.0f, -0.02f, -0.05f },true,  { 0.11f, 0.06f, 0.24f },    4 },
        { "Right Hip",            0, { 0.10f, -0.05f, 0.0f }, false, {},                         0 },   // 25
        { "Right Thigh",         25, { 0.0f, -0.21f, 0.0f },  true,  { 0.14f, 0.42f, 0.14f },    3 },
        { "Right Knee",          25, { 0.0f, -0.42f, 0.0f },  false, {},                         0 },   // 27
        { "Right Shin",          27, { 0.0f, -0.20f, 0.0f },  true,  { 0.12f, 0.40f, 0.12f },    3 },
        { "Right Foot",          27, { 0.0f, -0.43f, 0.0f },  false, {},                         0 },   // 29
        { "Right Foot Box",      29, { 0.0f, -0.02f, -0.05f },true,  { 0.11f, 0.06f, 0.24f },    4 },
    };
    return parts;
}

void EditorApp::BuildBoxPerson(Brick* root)
{
    static const vec4 colors[] = { { 0.33f, 0.45f, 0.78f, 1 }, { 0.28f, 0.38f, 0.66f, 1 }, { 0.93f, 0.78f, 0.62f, 1 },
                                   { 0.22f, 0.24f, 0.30f, 1 }, { 0.12f, 0.12f, 0.13f, 1 } };
    // its environment collider: walls stop it, it stands on floors (Use Gravity), climbs steps
    AddComponent(root, "CharacterController", { {"Center", {0.0f, 0.9f, 0.0f}}, {"Radius", 0.28f}, {"Height", 1.8f}, {"Use Gravity", true} });
    std::vector<Brick*> made;
    for (const BoxPersonPart& p : BoxPersonLayout()) {
        Brick* parent = p.parent < 0 ? root : made[(size_t)p.parent];
        Brick* b = scene.CreateBrick(p.name, parent);
        b->transform.position = p.pos;
        if (p.box) {
            b->transform.scale = p.size;
            const vec4& c = colors[p.color];
            // Material first: a Mesh Renderer adds a plain white one if the brick has none
            AddComponent(b, "Material", { {"Values", { {"u_Color", { c.r, c.g, c.b, c.a }}, {"u_Smoothness", { 0.3f, 0.0f, 0.0f, 0.0f }} }} });
            AddComponent(b, "MeshRenderer", { {"Mesh", 0} });
            AddComponent(b, "BoxCollider", { {"Layer", 2} });     // a hitbox: shots hit it, walking + physics don't
        }
        made.push_back(b);
    }
}

Brick* EditorApp::CreateBrick(Preset preset, Brick* parent, const std::string& modelPath)
{
    RecordUndo();
    static const char* names[] = { "Brick", "Cube", "Sphere", "Plane", "Cylinder", "Camera", "Directional Light", "Point Light", "Spot Light", "Model", "Skinmesh", "Particle System", "Box Person" };
    static_assert(sizeof(names) / sizeof(names[0]) == (size_t)Preset::BoxPerson + 1, "one name per Preset");
    std::string name = names[(int)preset];
    if (preset == Preset::Model || preset == Preset::Skinmesh) name = fs::path(modelPath).stem().string();

    Brick* b = scene.CreateBrick(name, parent);
    if (!parent) b->transform.position = glm::round(sceneView.camera.pivot * 2.0f) * 0.5f;   // where you're looking

    switch (preset) {
        case Preset::Empty: break;   // an empty brick: no components
        case Preset::Cube:     AddComponent(b, "MeshRenderer", { {"Mesh", 0} }); AddComponent(b, "BoxCollider"); break;
        case Preset::Sphere:   AddComponent(b, "MeshRenderer", { {"Mesh", 1} }); AddComponent(b, "SphereCollider"); break;
        case Preset::Plane:    AddComponent(b, "MeshRenderer", { {"Mesh", 2} }); AddComponent(b, "MeshCollider"); b->transform.position.y = 0; break;
        case Preset::Cylinder: AddComponent(b, "MeshRenderer", { {"Mesh", 3} }); AddComponent(b, "BoxCollider", { {"Size", {1, 2, 1}} }); break;
        case Preset::Camera:   AddComponent(b, "Camera"); break;
        case Preset::DirectionalLight:
            AddComponent(b, "Light", { {"Type", 0} });
            b->transform.rotation = vec3(-50, -30, 0);
            break;
        case Preset::PointLight: AddComponent(b, "Light", { {"Type", 1} }); break;
        case Preset::SpotLight:
            AddComponent(b, "Light", { {"Type", 2}, {"Intensity", 2.5}, {"Range", 12.0} });
            b->transform.rotation = vec3(-60.0f, 0.0f, 0.0f);     // tilted down so it lights the floor
            b->transform.position.y += 3.0f;
            break;
        case Preset::Model:      AddComponent(b, "MeshRenderer", { {"Mesh", 4}, {"Model", modelPath} }); break;
        case Preset::Skinmesh:   AddComponent(b, "Skinmesh", { {"Foundation (.sf)", modelPath} }); break;   // + Skin Skeleton
        case Preset::ParticleSystem:
            if (!AddComponent(b, "ParticleSystem")) Log::Warn("Particle System isn't available yet - wait for Plugins to compile");
            b->transform.rotation = vec3(-90.0f, 0.0f, 0.0f);     // the cone points up
            break;
        case Preset::BoxPerson: BuildBoxPerson(b); break;
    }
    Select(b);
    MarkDirty();
    return b;
}

Brick* EditorApp::EnsureSceneSettings()
{
    for (Brick* b : scene.AllBricks())
        for (auto& c : b->GetComponents())
            if (std::string(c->TypeName()) == "SceneSettings") return b;
    if (!ComponentRegistry::Find("SceneSettings")) return nullptr;   // Plugins not compiled yet
    Brick* b = scene.CreateBrick("Scene Settings");
    b->hideInExplorer = true;              // edited in the Scene Settings tab, not the explorer
    b->AddComponent("SceneSettings");
    MarkDirty();
    return b;
}

bool EditorApp::DropAsset(const std::string& path, Brick* parent)
{
    std::string ext = fs::path(path).extension().string();
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    uint64_t parentId = parent ? parent->id : 0;
    if (ext == ".obj" || ext == ".fbx")
        Defer([this, path, parentId] { CreateBrick(Preset::Model, scene.Find(parentId), path); });
    else if (ext == ".sf")
        Defer([this, path, parentId] { CreateBrick(Preset::Skinmesh, scene.Find(parentId), path); });
    else if (ext == ".scene")
        Defer([this, path] { AskToOpenScene(path); });
    else if (ext == ".lua")
        Defer([this, path, parentId] { AttachLuaScript(path, scene.Find(parentId)); });
    else if (ext == ".mat" || ext == ".pmat")
        Defer([this, path, parentId] { AttachMaterialFile(path, scene.Find(parentId)); });
    else if (Media::IsVideoFile(path) || Media::IsGif(path) || Media::IsAudioFile(path))
        Defer([this, path, parentId] { AttachMedia(path, scene.Find(parentId)); });
    else return false;
    return true;
}

// Dropping a .lua: onto a brick -> add a Lua Script running it; elsewhere -> the selected brick,
// or a new brick named after the script.
void EditorApp::AttachLuaScript(const std::string& path, Brick* target)
{
    if (!ComponentRegistry::Find("LuaScript")) { Log::Warn("Lua Script isn't available yet - wait for Plugins to compile"); return; }
    RecordUndo();
    if (!target) target = Selected();
    if (!target) target = scene.CreateBrick(fs::path(path).stem().string());
    Component* c = target->AddComponent("LuaScript");
    if (!c) return;
    Json data = Json::object();
    data["Script"] = path;
    JsonReader reader(data);
    c->Reflect(reader);
    c->OnValidate();
    Select(target);
    MarkDirty();
    Log::Info("Added Lua Script %s to '%s'", path.c_str(), target->name.c_str());
}

// Dropping a .mat onto a brick: its Material uses (shares) that file
void EditorApp::AttachMaterialFile(const std::string& path, Brick* target)
{
    if (!target) target = Selected();
    if (!target) { Log::Warn("Drop the material onto a brick (in the Scene view or the Foundation Explorer)"); return; }
    if (!ComponentRegistry::Find("Material")) return;
    RecordUndo();
    // a Particle System on the brick: the material goes to its Renderer section instead
    for (auto& c : target->GetComponents())
        if (std::string(c->TypeName()) == "ParticleSystem") {
            Json data = Json::object();
            data["Particle Material"] = path;
            JsonReader reader(data);
            c->Reflect(reader);
            c->OnValidate();
            Select(target);
            MarkDirty();
            Log::Info("'%s' particles now use %s", target->name.c_str(), path.c_str());
            return;
        }
    Component* mat = nullptr;
    for (auto& c : target->GetComponents()) if (std::string(c->TypeName()) == "Material") mat = c.get();
    if (!mat) mat = target->AddComponent("Material");
    if (!mat) return;
    Json data = Json::object();
    data["Material File"] = path;
    JsonReader reader(data);
    mat->Reflect(reader);
    mat->OnValidate();
    Select(target);
    MarkDirty();
    Log::Info("'%s' now uses %s", target->name.c_str(), path.c_str());
}

// Dropping a video / GIF / sound file onto a brick sets up the components for it:
//   video or GIF -> Animated Texture + a Stream Texture (.stex) + the Material's texture slot,
//                   + Sound (Stream) if the video has sound
//   sound file   -> Sound (Normal)
void EditorApp::AttachMedia(const std::string& path, Brick* target)
{
    if (!ComponentRegistry::Find("Sound")) { Log::Warn("Media components aren't available yet - wait for Plugins to compile"); return; }
    RecordUndo();
    if (!target) target = Selected();
    if (!target) target = scene.CreateBrick(fs::path(path).stem().string());
    auto setFields = [](Component* c, const Json& data) { if (!c) return; JsonReader r(data); c->Reflect(r); c->OnValidate(); };

    if (Media::IsAudioFile(path)) {
        setFields(target->AddComponent("Sound"), Json{ {"Sound Type", 1}, {"Clip", path} });
        Log::Info("Added Sound (%s) to '%s'", path.c_str(), target->name.c_str());
    } else {
        Media::Info info = Media::Probe(path);
        if (!info.ok) Log::Warn("%s: %s", path.c_str(), info.error.c_str());
        int w = info.width > 0 ? info.width : 512, h = info.height > 0 ? info.height : 512;
        if (w > 1280) { h = h * 1280 / w; w = 1280; }
        std::string stex = (fs::path(path).parent_path() / (fs::path(path).stem().string() + ".stex")).generic_string();
        if (!fs::exists(stex)) StreamTexture::CreateStreamFile(stex, w, h);
        setFields(target->AddComponent("AnimatedTexture"), Json{ {"Source", path}, {"Stream To", stex} });
        // show it: put the .stex in the Material's first texture slot
        Component* mat = nullptr;
        for (auto& c : target->GetComponents()) if (std::string(c->TypeName()) == "Material") mat = c.get();
        if (mat) {
            Json d; { JsonWriter w2(d); mat->Reflect(w2); }
            if (Shader* s = Assets::GetShader(d.value("Shader", std::string(Assets::DefaultShader))))
                for (auto& p : s->Properties())
                    if (p.type == ShaderProperty::Texture) {
                        Json tex = d.contains("Textures") ? d["Textures"] : Json::object();
                        tex[p.name] = stex;
                        setFields(mat, Json{ {"Textures", tex}, {"Values", d.value("Values", Json::object())} });
                        break;
                    }
        }
        if (info.hasAudio && !info.isGif) setFields(target->AddComponent("Sound"), Json{ {"Sound Type", 0} });
        Log::Info("Added Animated Texture (%s -> %s) to '%s'", path.c_str(), stex.c_str(), target->name.c_str());
    }
    Select(target);
    MarkDirty();
}

void EditorApp::DuplicateSelected()
{
    if (HasUISelection()) {                                      // a UI element or layer
        if (IsPlaying()) return;
        RecordUndo();
        if (UIElement* e = SelectedUIElement()) { if (UIElement* c = scene.UI().Duplicate(e)) SelectUI(SelectedUILayer()->id, c->id); }
        else if (UILayer* l = SelectedUILayer()) { if (UILayer* c = scene.UI().DuplicateLayer(l)) SelectUI(c->id, 0); }
        MarkDirty();
        return;
    }
    Brick* sel = Selected();
    if (!sel) return;
    RecordUndo();
    Json tree = SceneSerializer::SerializeBrickTree(sel);
    Brick* copy = SceneSerializer::InstantiateBrickTree(scene, tree, sel->GetParent(), /*newIds*/ true);
    if (copy) { copy->SetSiblingIndex(sel->GetSiblingIndex() + 1); Select(copy); }
    MarkDirty();
}

void EditorApp::DeleteSelected()
{
    if (HasUISelection()) {                                      // a UI element or layer
        if (IsPlaying()) return;
        RecordUndo();
        if (UIElement* e = SelectedUIElement()) scene.UI().RemoveElement(e);
        else if (UILayer* l = SelectedUILayer()) scene.UI().RemoveLayer(l);
        SelectUI(0, 0);
        MarkDirty();
        return;
    }
    Brick* sel = Selected();
    if (!sel) return;
    RecordUndo();
    if (IsPlaying()) sel->Destroy();
    else scene.DestroyImmediate(sel);
    selectedId = 0;
    MarkDirty();
}

// =============================================================================
//  Play mode
// =============================================================================
void EditorApp::Play()
{
    animationPanel.StopPreview(*this);                            // put previewed poses back before the snapshot
    if (IsPlaying()) return;
    if (module.IsBuilding()) Log::Warn("Still compiling - playing with the previous code.");
    m_playSnapshot = SceneSerializer::SerializeScene(scene);

    // Crash safety: if a script crashes the editor, your scene is in tmp/
    Files::WriteAtomic("tmp/PlayModeBackup.scene", m_playSnapshot.dump(2));

    if (console.clearOnPlay) Log::Clear();
    Log::Info("Play mode: started (scene backup: tmp/PlayModeBackup.scene)");
    ApplySettingsToScene();
    scene.BeginPlay();
    ImGui::SetWindowFocus("Game");   // switch the middle tabs to the Game view
}

void EditorApp::Stop()
{
    Audio::StopAll();                                             // no sound left over from Play mode
    if (!IsPlaying()) return;
    popups.CloseAll();                                            // popup scenes end first, then the main one
    scene.EndPlay();
    std::string path = scene.path, name = scene.name;
    SceneSerializer::DeserializeScene(scene, m_playSnapshot);   // undo everything Play changed
    scene.path = path;
    scene.name = name;
    Input::ReleaseAll();
    GraphicsDevice::ApplyVSync(ProjectSettings::Get().vsync);                 // undo scripts' GPU::SetTripleBuffering ...
    GraphicsDevice::SetFrameRateLimit(ProjectSettings::Get().FrameRateLimit()); // ... and GPU::SetFrameRateLimit
    Log::Info("Play mode: stopped");
    ImGui::SetWindowFocus("Scene");  // back to the Scene tab
    if (m_reloadAfterStop) { m_reloadAfterStop = false; ReloadModule(); }
}

void EditorApp::TogglePause()
{
    if (IsPlaying()) scene.SetPaused(!scene.IsPaused());
}

// =============================================================================
//  Undo / Redo
// =============================================================================
void EditorApp::RecordUndo()
{
    if (IsPlaying()) return;
    m_undo.push_back(SceneSerializer::SerializeScene(scene).dump());
    if (m_undo.size() > kMaxUndo) m_undo.pop_front();
    m_redo.clear();
    MarkDirty();
}

void EditorApp::Undo()
{
    if (!CanUndo()) return;
    std::string path = scene.path;
    m_redo.push_back(SceneSerializer::SerializeScene(scene).dump());
    SceneSerializer::DeserializeScene(scene, Json::parse(m_undo.back()));
    m_undo.pop_back();
    scene.path = path;
    MarkDirty();
}

void EditorApp::Redo()
{
    if (!CanRedo()) return;
    std::string path = scene.path;
    m_undo.push_back(SceneSerializer::SerializeScene(scene).dump());
    SceneSerializer::DeserializeScene(scene, Json::parse(m_redo.back()));
    m_redo.pop_back();
    scene.path = path;
    MarkDirty();
}

// =============================================================================
//  Editor state (tmp/EditorState.json)
// =============================================================================
void EditorApp::SaveEditorState()
{
    Json j;
    j["lastScene"] = scene.path;
    j["layoutVersion"] = 3;   // 2 = Animation Controller in the bottom dock, 3 = UI Layers tab next to the Foundation Explorer
    const EditorCamera& c = sceneView.camera;
    j["camera"] = { {"pivot", {c.pivot.x, c.pivot.y, c.pivot.z}}, {"distance", c.distance}, {"yaw", c.yaw}, {"pitch", c.pitch} };
    j["windows"] = { {"hierarchy", showHierarchy}, {"inspector", showInspector}, {"scene", showScene},
                     {"game", showGame}, {"project", showProject}, {"console", showConsole}, {"uilayers", showUILayers} };
    std::error_code ec;
    fs::create_directories("tmp", ec);
    Files::WriteAtomic("tmp/EditorState.json", j.dump(2));
}

void EditorApp::LoadEditorState()
{
    std::ifstream f("tmp/EditorState.json");
    if (!f) return;
    try {
        Json j = Json::parse(f);
        if (j.value("layoutVersion", 1) < 2) m_moveAnimationToBottom = 10;   // older layout: move the tab once
        if (j.value("layoutVersion", 1) < 3) m_dockUILayers = 10;
        if (j.contains("camera")) {
            auto& c = j["camera"];
            EditorCamera& cam = sceneView.camera;
            if (c.contains("pivot")) cam.pivot = vec3(c["pivot"][0], c["pivot"][1], c["pivot"][2]);
            cam.distance = c.value("distance", cam.distance);
            cam.yaw = c.value("yaw", cam.yaw);
            cam.pitch = c.value("pitch", cam.pitch);
        }
        if (j.contains("windows")) {
            auto& w = j["windows"];
            showHierarchy = w.value("hierarchy", true); showInspector = w.value("inspector", true);
            showScene = w.value("scene", true); showGame = w.value("game", true);
            showProject = w.value("project", true); showConsole = w.value("console", true);
            showUILayers = w.value("uilayers", true);
        }
    } catch (...) {}
}

// =============================================================================
//  Shortcuts
// =============================================================================
void EditorApp::HandleShortcuts()
{
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;   // typing in a text box
    const ImGuiInputFlags global = ImGuiInputFlags_RouteGlobal;

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, global))                  SaveScene();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, global)) m_saveAsOpen = true;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N, global))                  { if (sceneDirty) { m_pendingOpenPath = "<new>"; m_askSaveOpen = true; } else NewScene(); }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, global))                  m_openSceneOpen = true;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, global))                  Undo();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, global) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, global)) Redo();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D, global))                  Defer([this] { DuplicateSelected(); });
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_P, global))                  Defer([this] { IsPlaying() ? Stop() : Play(); });
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, global)) TogglePause();
    if (!(IsPlaying() && gameView.HasFocus()) && ImGui::Shortcut(ImGuiKey_F1, global)) OpenDocs();   // (F1 in a playing game is the game's)
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_R, global))                  Recompile();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_B, global))                  showBuild = true;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_N, global)) Defer([this] { CreateBrick(Preset::Empty); });
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && !(IsPlaying() && gameView.HasFocus()))
        Defer([this] { DeleteSelected(); });
    if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && selectedId) hierarchy.BeginRename(selectedId);
    if (ImGui::IsKeyPressed(ImGuiKey_F2, false) && HasUISelection()) uiLayers.BeginRename(selectedUIElement ? selectedUIElement : selectedUILayer);
}

// =============================================================================
//  Dock space, menu bar, toolbar
// =============================================================================
void EditorApp::DrawDockSpace()
{
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##EditorRoot", nullptr, flags);
    ImGui::PopStyleVar(3);

    DrawMenuBar();
    DrawToolbar();

    ImGuiID dockId = ImGui::GetID("EditorDockSpace");
    if (m_resetLayout || ImGui::DockBuilderGetNode(dockId) == nullptr) {
        BuildDefaultLayout(dockId);
        m_resetLayout = false;
    }
    ImGui::DockSpace(dockId, ImVec2(0, 0));
    ImGui::End();
}

void EditorApp::BuildDefaultLayout(unsigned int dockId)
{
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::DockBuilderRemoveNode(dockId);
    ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockId, vp->WorkSize);
    ImGuiID center = dockId;
    //   left:   Foundation Explorer (every brick in the scene)
    //   middle: Scene | Game | Code   <- tabs, like a browser
    //   right:  Inspector (the selected brick) | Scene Settings   <- tabs
    //   bottom: Logs | Project (file explorer) | Animation Controller   <- tabs, under the middle
    ImGuiID right  = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.24f, nullptr, &center);
    ImGuiID left   = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.22f, nullptr, &center);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.28f, nullptr, &center);
    ImGui::DockBuilderDockWindow("Foundation Explorer", left);
    ImGui::DockBuilderDockWindow("UI Layers", left);   // a tab next to it: UI is its own object system

    ImGui::DockBuilderDockWindow("Inspector", right);
    ImGui::DockBuilderDockWindow("Scene Settings", right);
    ImGui::DockBuilderDockWindow("Project Settings", right);
    ImGui::DockBuilderDockWindow("Scene", center);
    ImGui::DockBuilderDockWindow("Game", center);
    ImGui::DockBuilderDockWindow("Code", center);
    ImGui::DockBuilderDockWindow("Logs", bottom);      // docked first = the tab shown first
    ImGui::DockBuilderDockWindow("Project", bottom);
    ImGui::DockBuilderDockWindow("Animation Controller", bottom);
    ImGui::DockBuilderFinish(dockId);
    m_moveAnimationToBottom = 0;   // the new layout already has it there
    m_dockUILayers = 0;
    m_focusDefaultTabs = 4;   // windows join their docks over the next frame or two
}

static void PresetMenu(EditorApp& app, Brick* parent)
{
    using P = EditorApp::Preset;
    if (ImGui::MenuItem("Empty Brick", parent ? nullptr : "Ctrl+Shift+N")) app.Defer([&app, parent] { app.CreateBrick(P::Empty, parent); });
    if (ImGui::BeginMenu("3D Object")) {
        if (ImGui::MenuItem("Cube"))     app.Defer([&app, parent] { app.CreateBrick(P::Cube, parent); });
        if (ImGui::MenuItem("Sphere"))   app.Defer([&app, parent] { app.CreateBrick(P::Sphere, parent); });
        if (ImGui::MenuItem("Plane"))    app.Defer([&app, parent] { app.CreateBrick(P::Plane, parent); });
        if (ImGui::MenuItem("Cylinder")) app.Defer([&app, parent] { app.CreateBrick(P::Cylinder, parent); });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Light")) {
        if (ImGui::MenuItem("Directional Light")) app.Defer([&app, parent] { app.CreateBrick(P::DirectionalLight, parent); });
        if (ImGui::MenuItem("Point Light"))       app.Defer([&app, parent] { app.CreateBrick(P::PointLight, parent); });
        if (ImGui::MenuItem("Spot Light"))        app.Defer([&app, parent] { app.CreateBrick(P::SpotLight, parent); });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Effects")) {
        if (ImGui::MenuItem("Particle System")) app.Defer([&app, parent] { app.CreateBrick(P::ParticleSystem, parent); });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Character")) {
        if (ImGui::MenuItem("Box Person")) app.Defer([&app, parent] { app.CreateBrick(P::BoxPerson, parent); });
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("A person made of boxes with a joint brick at every bend (hips, knees, feet, spine, neck,\n"
                              "shoulders, elbows, hands) - ready to rig. A Character Controller keeps it out of walls;\n"
                              "the boxes are hitboxes.");
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Camera")) app.Defer([&app, parent] { app.CreateBrick(P::Camera, parent); });
}

void DrawCreateBrickMenu(EditorApp& app, Brick* parent) { PresetMenu(app, parent); }

void EditorApp::DrawMenuBar()
{
    if (!ImGui::BeginMenuBar()) return;

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Scene", "Ctrl+N"))        { if (sceneDirty) { m_pendingOpenPath = "<new>"; m_askSaveOpen = true; } else NewScene(); }
        if (ImGui::MenuItem("Open Scene...", "Ctrl+O"))    m_openSceneOpen = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S"))             SaveScene();
        if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S")) m_saveAsOpen = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Save as Template..."))        m_saveTemplateOpen = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Open Project Folder"))        Platform::OpenExternally(Project::Directory());
        if (ImGui::MenuItem("Open Log Folder"))            Platform::OpenExternally(Project::Directory() + "/Log");
        ImGui::Separator();
        if (ImGui::MenuItem("Exit"))                       RequestQuit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, CanUndo())) Undo();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, CanRedo())) Redo();
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, selectedId != 0 || HasUISelection())) Defer([this] { DuplicateSelected(); });
        if (ImGui::MenuItem("Delete", "Del", false, selectedId != 0 || HasUISelection()))       Defer([this] { DeleteSelected(); });
        if (ImGui::MenuItem("Frame Selected", "F", false, selectedId != 0)) sceneView.FrameSelected(*this);
        ImGui::Separator();
        if (ImGui::MenuItem(IsPlaying() ? "Stop" : "Play", "Ctrl+P"))   Defer([this] { IsPlaying() ? Stop() : Play(); });
        if (ImGui::MenuItem("Pause", "Ctrl+Shift+P", scene.IsPaused(), IsPlaying())) TogglePause();
        ImGui::Separator();
        if (ImGui::MenuItem("Project Settings...")) showSettings = true;
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Brick")) {
        PresetMenu(*this, nullptr);
        ImGui::Separator();
        if (ImGui::MenuItem("Create Empty Child", nullptr, false, selectedId != 0))
            Defer([this] { CreateBrick(Preset::Empty, Selected()); });
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Component")) {
        Brick* sel = Selected();
        if (!sel) ImGui::TextDisabled("Select a brick first");
        else {
            std::string lastCategory;
            for (const ComponentInfo* info : ComponentRegistry::All()) {
                if (ImGui::MenuItem(info->menuPath.c_str())) {
                    std::string type = info->name;
                    uint64_t id = sel->id;
                    Defer([this, type, id] { if (Brick* b = scene.Find(id)) { RecordUndo(); AddComponent(b, type); } });
                }
            }
            if (ComponentRegistry::All().empty()) ImGui::TextDisabled("Plugins not compiled yet");
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Build")) {
        if (ImGui::MenuItem("Build Game...", "Ctrl+B"))                                     showBuild = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Recompile Plugins + Scripts", "Ctrl+R", false, !IsCompiling())) Recompile();
        bool autoRe = ProjectSettings::Get().autoRecompile;
        if (ImGui::MenuItem("Auto Recompile", nullptr, &autoRe)) { ProjectSettings::Get().autoRecompile = autoRe; ProjectSettings::Get().Save(); }
        ImGui::Separator();
        if (ImGui::MenuItem("Open Assets Folder"))  Platform::OpenExternally(Project::Directory() + "/Assets");
        if (ImGui::MenuItem("Open Plugins Folder")) Platform::OpenExternally(Project::Directory() + "/Plugins");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Window")) {
        ImGui::MenuItem("Foundation Explorer", nullptr, &showHierarchy);
        ImGui::MenuItem("UI Layers", nullptr, &showUILayers);
        ImGui::MenuItem("Inspector", nullptr, &showInspector);
        ImGui::MenuItem("Scene Settings", nullptr, &showSceneSettings);
        ImGui::MenuItem("Animation Controller", nullptr, &showAnimation);
        ImGui::MenuItem("Scene", nullptr, &showScene);
        ImGui::MenuItem("Game", nullptr, &showGame);
        ImGui::MenuItem("Code", nullptr, &showCode);
        ImGui::MenuItem("Project", nullptr, &showProject);
        ImGui::MenuItem("Logs", nullptr, &showConsole);
        ImGui::MenuItem("Project Settings", nullptr, &showSettings);
        ImGui::Separator();
        if (ImGui::MenuItem("Reset Layout")) {
            showHierarchy = showInspector = showScene = showGame = showProject = showConsole = showCode = showSceneSettings = showAnimation = true;
            showUILayers = true;
            m_resetLayout = true;
        }
        ImGui::MenuItem("ImGui Demo (widget reference)", nullptr, &showDemo);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Documentation", "F1")) OpenDocs();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The scripting reference (C++ and Lua) and the guides, in your web browser");
        if (ImGui::MenuItem("About / Shortcuts")) showAbout = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Vulkan Test Window")) LaunchVulkanTestWindow();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Opens a window drawn with Vulkan on this GPU (a separate program)");
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
}

void EditorApp::OpenDocs()
{
    std::string err;
    if (!OpenDocumentation(err)) Log::Error("Documentation: %s", err.c_str());
}

void EditorApp::DrawToolbar()
{
    ImGuiStyle& style = ImGui::GetStyle();
    float h = ImGui::GetFrameHeight() + style.FramePadding.y * 2.0f;
    ImGui::BeginChild("##Toolbar", ImVec2(0, h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    ImGui::SetCursorPos(ImVec2(8, style.FramePadding.y));

    // Gizmo tools - keys 1 / 2 / 3 in the Scene view, 4 switches Global / Local
    const char* tools[] = { "Move", "Rotate", "Scale" };
    for (int i = 0; i < 3; ++i) {
        if (i) ImGui::SameLine();
        bool active = sceneView.gizmoOperation == i;
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, style.Colors[ImGuiCol_ButtonActive]);
        if (ImGui::Button(tools[i])) sceneView.gizmoOperation = i;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s (%d)", tools[i], i + 1);
        if (active) ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    if (ImGui::Button(sceneView.localSpace ? "Local" : "Global")) sceneView.localSpace = !sceneView.localSpace;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Gizmo axes: Global (world) or Local (the brick's own) - key 4");

    // Play / Pause / Step in the middle
    float playW = ImGui::CalcTextSize("Play").x + ImGui::CalcTextSize("Pause").x + ImGui::CalcTextSize("Step").x + style.FramePadding.x * 6 + style.ItemSpacing.x * 2;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 20.0f, (ImGui::GetWindowWidth() - playW) * 0.5f));
    bool playing = IsPlaying();
    if (playing) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.50f, 0.85f, 1.0f));
    if (ImGui::Button(playing ? "Stop" : "Play")) Defer([this] { IsPlaying() ? Stop() : Play(); });
    if (playing) ImGui::PopStyleColor();
    ImGui::SameLine();
    bool paused = scene.IsPaused();
    if (paused) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.55f, 0.15f, 1.0f));
    ImGui::BeginDisabled(!playing);
    if (ImGui::Button("Pause")) TogglePause();
    ImGui::EndDisabled();
    if (paused) ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::BeginDisabled(!playing || !paused);
    if (ImGui::Button("Step")) scene.Step();
    ImGui::EndDisabled();

    // Status on the right
    char status[320];
    std::snprintf(status, sizeof(status), "%s%s%s | %.0f FPS (work %.1f ms, GPU + screen %.1f ms%s)%s",
                  IsCompiling() ? "Compiling...  |  " : "",
                  module.IsLoaded() ? "" : "Plugins not loaded  |  ",
                  Platform::WindowSystemName(), fps, workMs, presentMs,
                  limitMs >= 0.5f ? (", limit " + std::to_string((int)(limitMs + 0.5f)) + " ms").c_str() : "",
                  ProjectSettings::GpuMessagesInUse() ? " | GPU Messages on: slower" : "");
    float w = ImGui::CalcTextSize(status).x;
    ImGui::SameLine(ImGui::GetWindowWidth() - w - 12.0f);
    ImGui::AlignTextToFramePadding();
    if (IsCompiling()) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "%s", status);
    else               ImGui::TextDisabled("%s", status);
    ImGui::EndChild();
}

// =============================================================================
//  Dialogs
// =============================================================================
// File > Save as Template...: the project, zipped (without tmp/, Builds/, Log/ and key files), for the launcher's
// New Project or to share. Saved in the user templates folder it shows up as a card straight away.
void EditorApp::DrawSaveTemplate()
{
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 40, 0), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Save as Template", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextWrapped("Zips this project so New Project can start from it - yours, or anyone's you give the zip to. "
                       "tmp/, Builds/, Log/, Backups/ and key files are left out.");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 26);
    ImGui::InputText("Name", m_templateName, sizeof(m_templateName));
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 26);
    ImGui::InputText("Description", m_templateDesc, sizeof(m_templateDesc));
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 26);
    ImGui::InputText("Zip file", m_templatePath, sizeof(m_templatePath));
    ImGui::SameLine();
    m_templatePicker.Button("Browse...##templ", m_templatePath, sizeof(m_templatePath), "Save the template as");
    std::error_code ec;
    bool inUserFolder = fs::path(m_templatePath).parent_path().lexically_normal() == fs::path(Templates::UserDirectory()).lexically_normal();
    ImGui::TextDisabled(inUserFolder ? "In your templates folder: it shows up in New Project right away."
                                     : "Outside your templates folder: share the zip, or use New Project > Add template... to use it.");
    ImGui::TextDisabled(fs::exists(fs::path(Project::Directory()) / "TemplatePreview.png", ec)
                        ? "Card picture: TemplatePreview.png from the project folder."
                        : "Tip: put a TemplatePreview.png (16:9) in the project folder for the card's picture.");
    if (sceneDirty) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "The open scene has unsaved changes - they're saved first.");
    if (!m_templateResult.empty()) ImGui::TextWrapped("%s", m_templateResult.c_str());
    ImGui::Separator();
    ImGui::BeginDisabled(!m_templateName[0] || !m_templatePath[0]);
    if (ImGui::Button("Save Template", ImVec2(ImGui::GetFontSize() * 9, 0))) {
        if (sceneDirty && !scene.path.empty()) SaveScene();
        std::string path = m_templatePath, err;
        if (fs::path(path).extension() != ".zip") path += ".zip";
        if (Templates::SaveProject(Project::Directory(), path, m_templateName, m_templateDesc, err)) {
            BE::Log::Info("Template saved: %s", path.c_str());
            m_templateResult = "Saved " + path;
            ImGui::CloseCurrentPopup();
        } else m_templateResult = "Couldn't save the template: " + err;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(ImGui::GetFontSize() * 6, 0))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void EditorApp::DrawModals()
{
    if (m_askSaveOpen)   { ImGui::OpenPopup("Save changes?");   m_askSaveOpen = false; }
    if (m_saveAsOpen)    { ImGui::OpenPopup("Save Scene As");   m_saveAsOpen = false; }
    if (m_openSceneOpen) { ImGui::OpenPopup("Open Scene");      m_openSceneOpen = false; }
    if (showAbout)       { ImGui::OpenPopup("About");           showAbout = false; }
    if (m_saveTemplateOpen) {
        m_saveTemplateOpen = false;
        const ProjectSettings& ps = ProjectSettings::Get();
        std::snprintf(m_templateName, sizeof(m_templateName), "%s", ps.productName.empty() ? Project::Name().c_str() : ps.productName.c_str());
        std::string file = m_templateName;
        for (char& c : file) if (!std::isalnum((unsigned char)c) && c != '-' && c != '_' && c != ' ') c = '_';
        std::snprintf(m_templatePath, sizeof(m_templatePath), "%s", (Templates::UserDirectory() + "/" + file + ".zip").c_str());
        m_templatePicker.ForFiles(Platform::PickKind::SaveFile, "Project templates (.zip)", ".zip", (file + ".zip").c_str());
        m_templateResult.clear();
        ImGui::OpenPopup("Save as Template");
    }
    DrawSaveTemplate();

    auto continueAfterSave = [this]() {
        if (m_pendingQuit) { m_quit = true; m_pendingQuit = false; }
        else if (m_pendingOpenPath == "<new>") NewScene();
        else if (!m_pendingOpenPath.empty()) OpenScene(m_pendingOpenPath);
        m_pendingOpenPath.clear();
    };

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Save changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Save changes to '%s'?", scene.path.empty() ? "Untitled" : scene.path.c_str());
        ImGui::Text("If you don't save, your changes will be lost.");
        ImGui::Separator();
        if (ImGui::Button("Save", ImVec2(110, 0))) {
            if (scene.path.empty()) SaveSceneAs("Assets/Scenes/Untitled.scene"); else SaveScene();
            ImGui::CloseCurrentPopup();
            continueAfterSave();
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't Save", ImVec2(110, 0))) { sceneDirty = false; ImGui::CloseCurrentPopup(); continueAfterSave(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) { m_pendingQuit = false; m_restart = false; m_pendingOpenPath.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Save Scene As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Scene name (saved in Assets/Scenes/):");
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool enter = ImGui::InputText("##name", m_saveAsName, sizeof(m_saveAsName), ImGuiInputTextFlags_EnterReturnsTrue);
        if ((ImGui::Button("Save", ImVec2(110, 0)) || enter) && m_saveAsName[0]) {
            SaveSceneAs(std::string("Assets/Scenes/") + m_saveAsName + ".scene");
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(420, 0), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Open Scene", nullptr)) {
        std::error_code ec;
        std::vector<std::string> scenes;
        for (auto& e : fs::recursive_directory_iterator("Assets", ec))
            if (e.is_regular_file(ec) && e.path().extension() == ".scene") scenes.push_back(e.path().generic_string());
        std::sort(scenes.begin(), scenes.end());
        if (scenes.empty()) ImGui::TextDisabled("No .scene files in Assets/");
        for (auto& s : scenes)
            if (ImGui::Selectable(s.c_str(), s == scene.path)) { ImGui::CloseCurrentPopup(); AskToOpenScene(s); }
        ImGui::Separator();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Brick Engine editor  (C++17, OpenGL 3.3, GLSL)");
        ImGui::TextDisabled("Platform: %s / %s", Platform::Name(), Platform::WindowSystemName());
        ImGui::SeparatorText("Unity -> Brick Engine");
        ImGui::BulletText("GameObject = Brick   |   empty GameObject = empty Brick   |   Hierarchy = Foundation Explorer");
        ImGui::BulletText("Rigidbody = Dynamic Bone   |   MonoBehaviour = Component (C++)");
        ImGui::BulletText("[SerializeField] = Reflect() fields   |   Debug.Log = Log::Info");
        ImGui::SeparatorText("Shortcuts");
        ImGui::BulletText("Scene view: WASD move, Q/E down/up, Shift faster, middle-drag rotate, Shift+middle-drag pan,");
        ImGui::BulletText("            right-drag look, wheel zoom, F frame");
        ImGui::BulletText("Move / Rotate / Scale gizmo: toolbar buttons (hold Ctrl while dragging to snap)");
        ImGui::BulletText("Ctrl+S save, Ctrl+Z / Ctrl+Y undo / redo, Ctrl+D duplicate, Del delete, F2 rename");
        ImGui::BulletText("Ctrl+P play / stop, Ctrl+Shift+P pause, Ctrl+R recompile");
        ImGui::Separator();
        if (ImGui::Button("Close", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// =============================================================================
//  Player mode (a built game)
// =============================================================================
void EditorApp::PlayerFrame(float dt)
{
    fps = fps * 0.95f + (dt > 0.0f ? 1.0f / dt : 0.0f) * 0.05f;
    std::fflush(stdout);
    FeedGameInput();
    if (IsPlaying() && !popups.Covering()) { ApplySettingsToScene(); scene.Tick(dt); }   // (paused under a full-screen popup)
    popups.Update(*this, dt);
    Audio::SetPaused(scene.IsPaused());
    if (!popups.Covering()) {                                   // hidden under a full-screen popup: nothing to update
        UIRender::UpdateWorldTextures(scene);
        SceneRenderer::RenderStreamCameras(scene, ImGui::GetTime(), true);
    }
    gameView.Draw(*this);
    if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) m_showStats = !m_showStats;
    DrawPlayerStats();
    popups.Render(*this);
}

void EditorApp::DrawPlayerStats()
{
    double now = ImGui::GetTime();
    bool logIt = now - m_statsLogTime >= 10.0;          // in the log every 10 s (and on F3)
    if (!m_showStats && !logIt) return;                 // (gathering them reads the OS: not every frame for nothing)
    Files::ArchiveStats st = Files::GetArchiveStats();
    auto mb = [](unsigned long long b) { return (double)b / (1024.0 * 1024.0); };
    double total = (double)std::max<unsigned long long>(1, st.totalBytes);
    double readPct = 100.0 * (double)st.readBytes / total, residentPct = std::min(100.0, 100.0 * (double)st.residentBytes / total);   // whole pages: padding can push it past the files' bytes
    if (logIt) {
        m_statsLogTime = now;
        Log::Info("Game data: %.1f%% of the archive loaded so far (%.1f of %.1f MB, %zu files) | archive in RAM now: %.1f%% (%.2f MB) | "
                  "whole game in RAM: %.1f MB | %.0f fps (work %.1f ms, GPU + screen %.1f ms, limit %.1f ms)",
                  readPct, mb(st.readBytes), mb(st.totalBytes), st.files, residentPct, mb(st.residentBytes), mb(st.processBytes), fps,
                  workMs, presentMs, limitMs);
    }
    if (!m_showStats) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();     // bottom-left: games put their own UI at the top
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + 10, vp->Pos.y + vp->Size.y - 10), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("##stats", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs);
    ImGui::Text("%.0f fps", fps);
    ImGui::Text("Frame: work %.1f ms, GPU + screen %.1f ms, FPS limit %.1f ms", workMs, presentMs, limitMs);
    ImGui::TextDisabled("(GPU + screen: waiting for the graphics card, the screen and the desktop)");
    ImGui::Text("Game archive: %.1f MB, %zu files", mb(st.totalBytes), st.files);
    ImGui::Text("Loaded from it so far: %.1f%% (%.1f MB)", readPct, mb(st.readBytes));
    ImGui::Text("Archive in RAM right now: %.1f%% (%.2f MB)", residentPct, mb(st.residentBytes));
    ImGui::Text("Whole game in RAM: %.1f MB", mb(st.processBytes));
    ImGui::TextDisabled("F3 hides this");
    ImGui::End();
}

} // namespace BE
