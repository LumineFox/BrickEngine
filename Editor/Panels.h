// =============================================================================
//  Panels.h  -  The editor windows (each one is drawn by its own .cpp file).
// =============================================================================
#pragma once
#include <mutex>
#include <atomic>
#include <thread>
#include "EditorCamera.h"
#include "Android/AndroidSdk.h"
#include "FolderPicker.h"
#include <memory>
#include "Core/Math.h"
#include "Graphics/Framebuffer.h"
#include "imgui.h"
#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>

namespace BE {

class EditorApp;
class Brick;

// Brick icon: solid + bright when the brick has components, outline when empty.
void DrawBrickIcon(ImDrawList* dl, ImVec2 pos, float size, bool filled, bool dim);
// White "script file" page (folded corner + text lines), shown for custom scripts
void DrawScriptIcon(ImDrawList* dl, ImVec2 pos, float size, bool dim);
// A component written by the user: a C++ script from Assets/ or a Lua Script -
// as opposed to the standard components that come from the Plugins folder.
bool IsCustomScript(const Component* c);
std::vector<std::string> CustomScriptNames(const Brick* b);   // e.g. {"Spinner (C++)", "Orbiter.lua"}

class HierarchyPanel {                      // Panels/Hierarchy.cpp
public:
    void Draw(EditorApp& app);
    void BeginRename(uint64_t id);
private:
    void DrawNode(EditorApp& app, Brick* b);
    char        m_filter[128] = "";
    uint64_t    m_renamingId = 0;
    std::string m_renameText;
    bool        m_focusRename = false;
    int         m_renameAge = 0;
    bool        m_showHidden = false;     // show bricks hidden from the explorer (e.g. Scene Settings)
};

// A new C++ script (Panels/Project.cpp): "my cool script" -> "MyCoolScript", and the file's starting code
std::string ScriptClassName(const std::string& name);
std::string CppScriptTemplate(const std::string& className);

class InspectorPanel {                      // Panels/Inspector.cpp
public:
    void Draw(EditorApp& app);
private:
    void DrawAddComponent(EditorApp& app, Brick* b);
    void DrawNewScriptDialog(EditorApp& app);
    char m_search[64] = "";
    bool m_showHidden = false;
    // Add Component > Scripting > New C++ Script...
    bool     m_newScript = false;
    uint64_t m_newScriptBrick = 0;
    char     m_newScriptName[64] = "NewScript";
};

class SceneViewPanel {                      // Panels/SceneView.cpp
public:
    void Draw(EditorApp& app, float dt);
    void FrameSelected(EditorApp& app);
    EditorCamera camera;
    int  gizmoOperation = 0;     // 0 move, 1 rotate, 2 scale
    bool localSpace = false;
    bool showGrid = true;
    bool showGizmos = true;
    bool wireframe = false;
    bool showPostFx = true;     // Scene Settings post-processing in the Scene view too
private:
    Framebuffer m_fb;
    bool m_gizmoWasUsing = false;
};

class GameViewPanel {                       // Panels/GameView.cpp
public:
    void Draw(EditorApp& app);
    bool HasFocus() const { return m_focused; }
    bool IsHovered() const { return m_hovered; }
private:
    Framebuffer m_fb;
    bool m_focused = false;
    bool m_hovered = false;
    double m_lastRender = -1e9;
};

class ProjectPanel {                        // Panels/Project.cpp
public:
    void Draw(EditorApp& app);
private:
    void Refresh();
    void DrawFolderTree(EditorApp& app, const std::string& dir, const char* label = nullptr);
    bool IsReadOnly(const std::string& path) const;   // engine files can be read, not changed
    void CreateMenu(EditorApp& app);
    std::string m_currentDir = "Assets";
    struct Entry { std::string name, path; bool isDir; };
    std::vector<Entry> m_entries;
    double m_lastRefresh = -10.0;
    std::string m_selected;
    // "create new" dialog
    int  m_createKind = 0;               // 1 folder, 2 script, 3 shader, 4 scene
    char m_createName[128] = "";
    std::string m_deletePath;
};

class CodeViewerPanel {                     // Panels/CodeViewer.cpp
public:
    void Draw(EditorApp& app);
    void Open(const std::string& path, int line = 0);   // opens (or switches to) a tab
    static bool FindComponentSource(const std::string& typeName, std::string& outPath, int& outLine);
private:
    struct File {
        std::string path;
        std::vector<std::string> lines;
        std::filesystem::file_time_type fileTime {};
        int scrollToLine = 0, highlightLine = 0;
    };
    void Load(File& f);
    std::vector<File> m_files;
    int    m_selectTab = -1;
    bool   m_focus = false;
    double m_lastCheck = 0.0;
};

class ConsolePanel {                        // Panels/Console.cpp
public:
    void Draw(EditorApp& app);
    bool clearOnPlay = true;
private:
    bool m_showInfo = true, m_showWarn = true, m_showError = true;
    bool m_autoScroll = true, m_collapse = false;
    char m_filter[128] = "";
    int  m_selected = -1;
    size_t m_lastCount = 0;
};

// The "Animation Controller" tab (middle): Animation page = record / edit .anim keys on a
// timeline; Controller page = the state graph of a .controller.   Panels/AnimationPanel.cpp
class AnimationPanel {
public:
    void Draw(EditorApp& app);
    void StopPreview(EditorApp& app);        // puts the bricks back as they were (before Play / when leaving)
    bool IsPreviewing() const { return m_previewing; }
    void OpenClip(const std::string& path);
    void ShowPage(int page) { m_requestPage = page; }   // 0 Animation, 1 Controller
    void OpenController(const std::string& path);
    void SetTime(float t)   { m_time = t; m_timeChanged = true; }
private:
    int  m_requestPage = -1;
    void DrawAnimationPage(EditorApp& app, Brick* target);
    void DrawControllerPage(EditorApp& app, Brick* target);
    void StartPreview(EditorApp& app, Brick* target);
    void SaveClip();
    void SaveController();
    float Snap(float t) const;
    int  m_page = 0;                          // 0 Animation, 1 Controller
    // animation page
    uint64_t    m_targetId = 0;
    std::string m_clipPath;
    std::shared_ptr<struct AnimationClip> m_clip;     // our own copy while editing
    float m_time = 0.0f, m_zoom = 160.0f, m_scroll = 0.0f;
    bool  m_playing = false, m_recording = false, m_timeChanged = false;
    int   m_selTrack = -1, m_selKey = -1;
    bool  m_draggingKey = false;
    bool  m_previewing = false;
    uint64_t m_previewTarget = 0;
    std::string m_restoreJson;                // the pose before previewing
    std::string m_recordBaseline;             // values last frame (to see what you changed)
    char  m_propFilter[64] = "";
    // controller page
    std::string m_ctrlPath;
    std::shared_ptr<struct AnimatorController> m_ctrl;
    int   m_selState = -1, m_selTransition = -1, m_dragState = -1;
    bool  m_linking = false;
    int   m_linkFrom = -1;                    // -2 = Any State
    float m_panX = 40.0f, m_panY = 40.0f;
};

class AssetInspectorPanel {                 // Panels/AssetInspector.cpp (the Inspector, for a file)
public:
    void Draw(EditorApp& app);
private:
    std::string m_path;              // file shown last frame
    std::string m_jsonText;          // generic JSON files (.stex, .sf ...)
    int         m_lines = 0;
    uintmax_t   m_bytes = 0;
};

// "UI Layers" tab (next to the Foundation Explorer): the scene's UI layers and their elements -
// their own object system, so they never clutter the brick tree.   Panels/UILayersPanel.cpp
class UILayer; class UIElement;
class UILayersPanel {
public:
    void Draw(EditorApp& app);
    void BeginRename(uint64_t layerOrElementId);
    // Game view editing (edit mode): click to select, drag to move, drag the corner to resize
    void GameViewEdit(EditorApp& app, ImVec2 imageMin, float displayScale, const vec2& gameSize, bool hovered);
private:
    void DrawLayer(EditorApp& app, UILayer* layer);
    void DrawElement(EditorApp& app, UILayer* layer, UIElement* e);
    void AddElementMenu(EditorApp& app, UILayer* layer, UIElement* parent);
    bool RenameField(EditorApp& app, uint64_t id, std::string& name);
    uint64_t    m_renamingId = 0;
    std::string m_renameText;
    bool        m_focusRename = false;
    // Game view dragging
    int         m_dragMode = 0;             // 0 none, 1 move, 2 resize
    bool        m_undoRecorded = false;
    vec2        m_dragLast { 0.0f };
};
// The Inspector's page for a selected UI layer / element (Panels/UIInspector.cpp)
void DrawUIInspector(EditorApp& app);

class SceneSettingsPanel {                  // Panels/SceneSettingsPanel.cpp
public:
    void Draw(EditorApp& app);
};

class BuildWindow {                         // Panels/BuildWindow.cpp  (Build > Build Game...)
public:
    void Draw(EditorApp& app, bool* open);
    ~BuildWindow();
    // --build-game: the same build without the window (this OS, or target 1 = the other one); the log goes
    // to the console. true = it worked.
    bool BuildFromCommandLine(EditorApp& app, const std::string& outDir, int target, bool appImage, bool zip);
private:
    void Start(EditorApp& app);
    void Log(const std::string& line);
    char m_out[1024] = "";
    FolderPicker m_outPicker;                   // its Browse... button
    bool m_strip = true;
    int  m_target = 0;                       // 0 = this computer's OS, 1 = the other one (cross-compile)
    bool m_builtOther = false;               // the last build was for the other OS (can't be run here)
    bool m_appImage = true;                  // Linux games: one .AppImage file instead of a folder
    bool m_zip = true;                       // also pack the game folder into one .zip (Windows games / Linux folders)
    bool m_confirmNewKey = false;
    std::vector<std::string> m_runArgs;      // "Run the game" with these (a game that needs --key-file)
    // ---- Android (Target: Android) - Panels/BuildWindow.cpp, the end ----
    void StartAndroid(EditorApp& app);
    void DrawAndroid(EditorApp& app);
    void DrawAndroidLicense(EditorApp& app);
    void InstallOnPhone();
    int  m_androidAbi = 0;                   // 0 arm64-v8a (phones), 1 x86_64 (emulator)
    int  m_androidKey = 0;                   // 0 the debug key (testing), 1 a release key file
    char m_androidKeyPath[1024] = "";
    std::unique_ptr<Android::SdkSetup> m_sdk;
    std::vector<Android::SdkLicense> m_licenseShown;
    bool m_licenseOpen = false, m_licenseTicked = false;
    int  m_licenseFor = 0;                   // 0 = before downloading, 1 = before building
    std::string m_apk, m_apkPackage;        // the last APK built
    std::thread m_thread;
    std::atomic<bool> m_running { false };
    std::atomic<int>  m_step { 0 };
    std::mutex m_lock;
    std::vector<std::string> m_log;
    bool m_done = false, m_ok = false;
    std::string m_exe;                       // the built game
};

class SettingsWindow {                      // Panels/ProjectSettingsWindow.cpp
public:
    void ShowPage(int category) { m_category = category; }   // 1 = Graphics
    void Draw(EditorApp& app, bool* open);
private:
    int m_category = 0;
};

} // namespace BE
