// =============================================================================
//  EditorApp.h  -  The editor: owns the scene, selection, play mode, undo,
//  the project's compiled code (Plugins + scripts) and all the panels.
// =============================================================================
#pragma once
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Scene/UILayer.h"
#include "Project/GameModule.h"
#include "Panels.h"
#include "PopupWindows.h"
#include "FolderPicker.h"
#include <functional>
#include <deque>

namespace BE {

class EditorApp {
public:
    // ---- Lifetime (called from main.cpp) ----
    bool Init();                       // after a project was opened
    void Frame(float dt);              // between ImGui::NewFrame() and ImGui::Render()
    void Shutdown();
    void RequestQuit();                // asks to save first if needed
    bool ShouldQuit() const { return m_quit; }
    void RequestRestart();             // quit (asks to save first) and start the editor again on this project
    bool ShouldRestart() const { return m_quit && m_restart; }
    std::string WindowTitle() const;

    // Player mode: this is a built game, not the editor. The code comes from the game archive, the start
    // scene plays at once and only the game view is drawn (full window) - Window Popups, UI layers and
    // input work exactly like Play in the editor. F3 shows how much of the game is in memory.
    bool playerMode = false;
    std::string startupNotice;      // a built game: a message from its launcher, shown until dismissed

    // Hooks set by main.cpp (keeps the editor independent of the window code)
    std::function<void(bool)> setVSync;
    std::function<void(const std::string&)> setTitle;

    // ---- Scene ----
    Scene scene;
    bool  sceneDirty = false;
    void  MarkDirty() { sceneDirty = true; }
    void  NewScene();
    bool  OpenScene(const std::string& path);
    void  SaveScene();
    void  SaveSceneAs(const std::string& path);
    void  AskToOpenScene(const std::string& path);   // asks to save the current one first

    // ---- Selection ----
    uint64_t selectedId = 0;
    Brick*   Selected() const { return scene.Find(selectedId); }
    void     Select(Brick* b) { selectedId = b ? b->id : 0; selectedAsset.clear(); selectedUILayer = selectedUIElement = 0; }
    // A file picked in the Project panel: the Inspector shows its settings
    std::string selectedAsset;
    void     SelectAsset(const std::string& path) { selectedAsset = path; selectedId = 0; selectedUILayer = selectedUIElement = 0; }
    // A UI layer or element (the "UI Layers" tab). element 0 = the layer itself.
    uint64_t selectedUILayer = 0, selectedUIElement = 0;
    bool     HasUISelection() const { return selectedUILayer != 0 || selectedUIElement != 0; }
    void     SelectUI(uint64_t layer, uint64_t element) { selectedUILayer = layer; selectedUIElement = element; selectedId = 0; selectedAsset.clear(); }
    UILayer*   SelectedUILayer() const;      // the layer of the selection (also when an element is selected)
    UIElement* SelectedUIElement() const;

    // ---- Bricks ----
    enum class Preset { Empty, Cube, Sphere, Plane, Cylinder, Camera, DirectionalLight, PointLight, SpotLight, Model, Skinmesh, ParticleSystem, BoxPerson };
    Brick* CreateBrick(Preset preset, Brick* parent = nullptr, const std::string& modelPath = "");
    void   BuildBoxPerson(Brick* root);       // Preset::BoxPerson: the joints + boxes under root
    Component* AddComponent(Brick* b, const std::string& type, const Json& data = Json::object());
    // Dropping a file from the Project window: .obj/.fbx -> model brick, .sf -> Skinmesh brick,
    // .scene -> open it. Returns false if the file type does nothing.
    bool DropAsset(const std::string& path, Brick* parent);
    // Makes sure the scene has a (hidden) "Scene Settings" brick. Returns it, or null if Plugins aren't loaded.
    Brick* EnsureSceneSettings();
    void   AttachLuaScript(const std::string& luaPath, Brick* target);
    void   AttachMaterialFile(const std::string& matPath, Brick* target);
    void   AttachMedia(const std::string& path, Brick* target);       // video / GIF / sound
    void   DuplicateSelected();
    void   DeleteSelected();

    // ---- Play mode ----
    bool IsPlaying() const { return scene.IsPlaying(); }
    void Play();
    void Stop();
    void TogglePause();

    // ---- Undo (whole-scene snapshots: simple and reliable) ----
    void RecordUndo();     // call BEFORE changing something
    void Undo();
    void Redo();
    bool CanUndo() const { return !m_undo.empty() && !IsPlaying(); }
    bool CanRedo() const { return !m_redo.empty() && !IsPlaying(); }

    // ---- Project code (Plugins/ + Assets/ C++) ----
    GameModule module;
    void Recompile();
    // Adds a C++ script component to a brick as soon as a compile has registered it (New C++ Script...)
    void AddScriptWhenCompiled(uint64_t brickId, const std::string& type);
    bool IsCompiling() const { return module.IsBuilding(); }

    // ---- Deferred actions (run after the UI is drawn, safe to modify the scene) ----
    void Defer(std::function<void()> fn) { m_deferred.push_back(std::move(fn)); }

    // ---- Panels ----
    HierarchyPanel hierarchy;
    InspectorPanel inspector;
    SceneViewPanel sceneView;
    GameViewPanel  gameView;
    ProjectPanel   project;
    ConsolePanel   console;
    CodeViewerPanel codeViewer;
    SettingsWindow settingsWindow;
    BuildWindow buildWindow;
    SceneSettingsPanel sceneSettings;
    AssetInspectorPanel assetInspector;
    AnimationPanel animationPanel;
    UILayersPanel  uiLayers;
    PopupWindows   popups;            // Window Popup components' desktop windows (Play mode)

    bool showHierarchy = true, showInspector = true, showScene = true, showGame = true;
    bool showProject = true, showConsole = true, showSettings = false, showBuild = false, showCode = true, showSceneSettings = true, showAnimation = true;
    bool showUILayers = true;
    bool showDemo = false, showAbout = false;
    float fps = 0.0f;
    // Where a frame's time goes (ms, smoothed), from the main loop: work = the game + editor on the CPU (updates,
    // issuing draws, the UI), present = handing the picture over (waiting for the GPU, VSync and the compositor),
    // limit = the FPS limit's sleep
    float workMs = 0.0f, presentMs = 0.0f, limitMs = 0.0f;
    void NoteFrameTimes(double work, double present, double limit)
    {
        auto ease = [](float& v, double x) { v = v == 0.0f ? (float)(x * 1000.0) : v * 0.92f + (float)(x * 1000.0) * 0.08f; };
        ease(workMs, work); ease(presentMs, present); ease(limitMs, limit);
    }

private:
    struct PendingScript { uint64_t brick; std::string type; bool retried = false; };
    std::vector<PendingScript> m_pendingScripts;
    void AddPendingScripts();
    void DrawMenuBar();
    void OpenDocs();                         // Help > Documentation / F1: the docs in the web browser
    void DrawToolbar();
    void DrawDockSpace();
    void BuildDefaultLayout(unsigned int dockId);
    void DrawModals();
    void HandleShortcuts();
    void UpdateProjectCode(float dt);
    void ReloadModule();
    void ApplySettingsToScene();
    void SaveEditorState();
    void LoadEditorState();
    void FeedGameInput();
    void UpdateCursorLock();                 // a game's Input::LockCursor (first-person mouse look)
    void PlayerFrame(float dt);
    void DrawPlayerStats();
    bool   m_showStats = false;
    std::string m_lastTitle;                 // the window title last set
    double m_statsLogTime = 0.0;

    Json m_playSnapshot;
    std::deque<std::string> m_undo, m_redo;
    std::vector<std::function<void()>> m_deferred;
    bool m_cursorLetGo = false;              // Escape let a locked cursor go (a click in the game takes it again)
    bool  m_quit = false;
    bool  m_restart = false;
    bool  m_resetLayout = false;
    int   m_focusDefaultTabs = 0;
    int   m_moveAnimationToBottom = 0;   // >0: an older saved layout - move the Animation Controller tab
                                         // next to Logs (tries for this many frames, until Logs is docked)
    int   m_dockUILayers = 0;            // >0: an older saved layout - put the UI Layers tab next to the Foundation Explorer
    float m_checkTimer = 0.0f;
    bool  m_reloadAfterStop = false;
    // modal state
    bool        m_askSaveOpen = false;
    std::string m_pendingOpenPath;
    bool        m_pendingQuit = false;
    bool        m_saveAsOpen = false;
    char        m_saveAsName[128] = "NewScene";
    bool        m_openSceneOpen = false;
    // File > Save as Template...
    bool        m_saveTemplateOpen = false;
    char        m_templateName[128] = "";
    char        m_templateDesc[256] = "";
    char        m_templatePath[1024] = "";
    std::string m_templateResult;
    FolderPicker m_templatePicker;
    void        DrawSaveTemplate();
};

// "Empty Brick / 3D Object / Light / Camera" menu items (used by several menus)
void DrawCreateBrickMenu(EditorApp& app, Brick* parent);

} // namespace BE
