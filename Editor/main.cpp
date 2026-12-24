// =============================================================================
//  main.cpp  -  Starts the editor.
//
//      build/BrickEditor                    project launcher (new / open / recent)
//      build/BrickEditor ~/BrickProjects/MyGame     open that project directly
//      build/BrickEditor --vulkan-test             a window drawn with Vulkan (checks your GPU / driver)
// =============================================================================
#include <cstdlib>
#include <vector>
#include "Project/Quality.h"
#include "Platform/Sandbox.h"
#include <cctype>
#include "EditorApp.h"
#include "EditorTheme.h"
#include "Launcher.h"
#include "VulkanTestWindow.h"
#include "Platform/Window.h"
#include "Platform/Platform.h"
#include "Project/Project.h"
#include "XR/XR.h"
#include "Project/ProjectVersion.h"
#include "Project/ProjectSettings.h"
#include "Graphics/GL.h"
#include "Graphics/GraphicsDevice.h"
#include "Graphics/VulkanGL.h"
#include "Graphics/GpuCaps.h"
#include "Graphics/Assets.h"
#include "Graphics/DebugDraw.h"
#include "Rendering/SceneRenderer.h"
#include "Core/Watchdog.h"
#include "Core/Log.h"
#include "Core/Crypto.h"
#include <algorithm>
#include <iterator>
#include "Core/Files.h"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "ImGuizmo.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "Audio/Audio.h"
#include <filesystem>
#include <memory>

using namespace BE;

// The engine folder is the one holding Templates/ and Engine/. The executable lives in build/,
// so look next to it first, then one folder up.
// ---- "Do you trust this project?" ----------------------------------------------------
// Shown before a project's code is loaded the first time it's opened on this PC.
struct TrustPrompt {
    bool active = false;
    bool rebuild = true;                 // ignore prebuilt libraries, compile what's in the folder
    int plugins = 0, scripts = 0, lua = 0;
    bool prebuilt = false;

    void Begin()
    {
        active = true;
        plugins = scripts = lua = 0;
        std::error_code ec;
        for (const char* root : { "Plugins", "Assets" })
            for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
                 it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                std::string ext = it->path().extension().string();
                if (ext == ".cpp" || ext == ".h") (std::string(root) == "Plugins" ? plugins : scripts)++;
                else if (ext == ".lua") lua++;
            }
        prebuilt = std::filesystem::exists("tmp/Build", ec) && !std::filesystem::is_empty("tmp/Build", ec);
        rebuild = prebuilt;
    }

    // 0 = still asking, 1 = trust, 2 = cancel
    int Draw()
    {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(620 * ImGui::GetFontSize() / 15.0f, 0), ImGuiCond_Always);
        int result = 0;
        ImGui::Begin("Do you trust this project?", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::TextWrapped("%s", Project::Directory().c_str());
        ImGui::Spacing();
        ImGui::TextWrapped("This project hasn't been opened on this PC before. Projects contain code that runs on your "
                           "computer with your permissions as soon as they're open - it can read, change or delete your files:");
        ImGui::BulletText("%d C++ file%s in Plugins/", plugins, plugins == 1 ? "" : "s");
        ImGui::BulletText("%d C++ script file%s in Assets/", scripts, scripts == 1 ? "" : "s");
        ImGui::BulletText("%d Lua script%s", lua, lua == 1 ? "" : "s");
        if (prebuilt) ImGui::BulletText("ready-made compiled code in tmp/Build (can't be read, only run)");
        ImGui::Spacing();
        ImGui::TextWrapped("Only open projects you made, or that come from someone you trust.");
        if (prebuilt) {
            ImGui::Spacing();
            ImGui::Checkbox("Rebuild the code from the source files (delete the ready-made compiled code)", &rebuild);
        }
        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Trust and Open", ImVec2(160 * ImGui::GetFontSize() / 15.0f, 0))) result = 1;
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120 * ImGui::GetFontSize() / 15.0f, 0))) result = 2;
        ImGui::End();
        if (result == 1 && prebuilt && rebuild) {
            std::error_code ec;
            std::filesystem::remove_all("tmp/Build", ec);
            std::filesystem::remove_all("tmp/Obj", ec);
            std::filesystem::remove_all("tmp/Cache", ec);
        }
        if (result) active = false;
        return result;
    }
};

// A project from another editor version: shown before anything of the project is compiled.
// Lists how many of this editor's project files (Plugins/, Shaders/) would overwrite / be added; the user
// picks Yes, Yes and back up, or No.
struct VersionPrompt {
    bool active = false;
    bool showFiles = false;
    ProjectVersion::Check check;

    // true: there's something to ask (Draw it); false: nothing to ask, carry on
    bool Begin()
    {
        check = ProjectVersion::Scan();
        if (check.state == ProjectVersion::State::Current) return false;
        bool changes = !check.overwrite.empty() || !check.add.empty();
        if (!changes) {
            if (check.state == ProjectVersion::State::Older) {
                std::string err;
                if (ProjectVersion::Write(err)) Log::Info("Project stamped as Brick Engine %s (its files already match this editor).", ProjectVersion::EngineVersion());
            } else Log::Warn("This project was last updated by Brick Engine %s, newer than this editor (%s).",
                             check.stamp.engine.c_str(), ProjectVersion::EngineVersion());
            return false;
        }
        active = true;
        showFiles = false;
        return true;
    }

    // 0 = still asking, 1 = answered (open the project)
    int Draw()
    {
        const bool newer = check.state == ProjectVersion::State::Newer;
        const float s = ImGui::GetFontSize() / 15.0f;
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(680 * s, 0), ImGuiCond_Always);
        ImGui::Begin(newer ? "This project is from a newer Brick Engine" : "Update this project?", nullptr,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::TextWrapped("%s", Project::Directory().c_str());
        ImGui::Spacing();
        const char* mine = ProjectVersion::EngineVersion();
        if (newer)
            ImGui::TextWrapped("This project was last updated by Brick Engine %s - newer than this editor (%s). Its files may "
                               "use things this editor doesn't have. Replacing them with this editor's versions would:",
                               check.stamp.engine.c_str(), mine);
        else if (!check.stamp.exists)
            ImGui::TextWrapped("This project was made before projects had version stamps. This editor (Brick Engine %s) has "
                               "its own versions of the project's engine files (Plugins/ and Shaders/). Updating would:", mine);
        else if (ProjectVersion::Compare(check.stamp.engine, mine) == 0)
            ImGui::TextWrapped("This editor's project files changed since this project was last updated (both Brick Engine %s). "
                               "Updating would:", mine);
        else
            ImGui::TextWrapped("This project was last updated by Brick Engine %s - this editor is %s. Updating its engine files "
                               "(Plugins/ and Shaders/) would:", check.stamp.engine.c_str(), mine);
        ImGui::Spacing();
        int n = (int)check.overwrite.size(), a = (int)check.add.size();
        if (n) ImGui::BulletText("overwrite %d file%s", n, n == 1 ? "" : "s");
        else   ImGui::BulletText("overwrite no files");
        if (a) ImGui::BulletText("add %d new file%s", a, a == 1 ? "" : "s");
        if (check.same) ImGui::BulletText("leave %d file%s that already match", check.same, check.same == 1 ? "" : "s");
        ImGui::TextDisabled("Your own files, other files in Plugins/ and everything in Assets/ are never touched.");
        ImGui::Checkbox("Show the files", &showFiles);
        if (showFiles) {
            ImGui::BeginChild("files", ImVec2(0, 160 * s), ImGuiChildFlags_Borders);
            for (auto& f : check.overwrite) ImGui::Text("overwrite   %s", f.c_str());
            for (auto& f : check.add)       ImGui::Text("add         %s", f.c_str());
            ImGui::EndChild();
        }
        ImGui::Spacing();
        ImGui::Separator();
        int choice = 0;                                   // 1 yes, 2 yes + backup, 3 no
        if (ImGui::Button(newer ? "Yes, use this editor's files" : "Yes, update", ImVec2(newer ? 200 * s : 120 * s, 0))) choice = 1;
        ImGui::SameLine();
        if (ImGui::Button("Yes, and back up the old files", ImVec2(230 * s, 0))) choice = 2;
        ImGui::SameLine();
        if (ImGui::Button("No, open it as it is", ImVec2(160 * s, 0))) choice = 3;
        ImGui::TextDisabled(newer ? "No is safest: the project stays as the newer editor left it."
                                  : "No: the project's code may not compile with this editor. You'll be asked again next time.");
        ImGui::End();
        if (!choice) return 0;
        if (choice != 3) {
            std::string backupDir, err;
            if (!ProjectVersion::Apply(check, choice == 2, backupDir, err)) Log::Error("Updating the project failed: %s", err.c_str());
        } else Log::Info("Project files left as they are (Brick Engine %s project, editor %s).",
                         check.stamp.exists ? check.stamp.engine.c_str() : "unstamped", ProjectVersion::EngineVersion());
        active = false;
        return 1;
    }
};

static std::string FindEngineDirectory()
{
    namespace fs = std::filesystem;
    // The folder with Engine/ (its headers) and Tools/Project.mk. With the source: 1-2 folders up from build/BrickEditor or
    // build/windows/BrickEditor.exe. In the editor-only download: the editor's own folder.
    fs::path dir = Platform::ExecutableDirectory();
    for (int up = 0; up < 4 && !dir.empty() && dir != dir.parent_path(); ++up, dir = dir.parent_path())
        if (fs::exists(dir / "Tools" / "Project.mk") && fs::exists(dir / "Engine")) return dir.string();
    return Platform::ExecutableDirectory();
}

// ImGui's OpenGL loader (imgui_impl_opengl3_loader.h): lets us hand it the Vulkan-backed functions
extern "C" {
typedef void (*GL3WglProc)(void);
typedef GL3WglProc (*GL3WGetProcAddressProc)(const char* proc);
int imgl3wInit2(GL3WGetProcAddressProc proc);
}

// --benchmark <seconds>: frame times of a built game (or of the editor with a project open),
// printed when it's done (and written to its log)
struct Benchmark {
    double seconds = 0.0, start = -1.0, previous = 0.0, began = -1.0;
    std::vector<double> frames;          // milliseconds
    bool Frame(double now)               // true = done
    {
        if (began < 0.0) began = now;
        if (start < 0.0) {
            if (now - began < 2.0) { previous = now; return false; }    // settling: shaders, first loads
            start = previous = now;
            return false;
        }
        frames.push_back((now - previous) * 1000.0);
        previous = now;
        if (now - start < seconds) return false;
        std::vector<double> sorted = frames;
        std::sort(sorted.begin(), sorted.end());
        double total = 0.0;
        for (double f : frames) total += f;
        double avg = total / (double)frames.size();
        auto pct = [&](double p) { return sorted[std::min(sorted.size() - 1, (size_t)(p * (double)(sorted.size() - 1)))]; };
        // "1% low": the average fps of the slowest 1% of frames
        size_t worst = std::max<size_t>(1, sorted.size() / 100);
        double worstTotal = 0.0;
        for (size_t i = sorted.size() - worst; i < sorted.size(); ++i) worstTotal += sorted[i];
        char line[256];
        std::snprintf(line, sizeof(line), "BENCHMARK frames=%zu avg_fps=%.1f avg_ms=%.3f median_ms=%.3f p99_ms=%.3f low1_fps=%.1f",
                      frames.size(), 1000.0 / avg, avg, pct(0.5), pct(0.99), 1000.0 / (worstTotal / (double)worst));
        std::printf("%s\n", line);        // (the log gets it too: printf goes to the log)
        std::fflush(stdout);
        return true;
    }
};

int main(int argc, char** argv)
{
    Platform::HardenProcess();        // before anything loads a library
    Project::SetEngineDirectory(FindEngineDirectory());
    Platform::StartOutputCapture();   // keep this first: printf / std::cout -> Logs (Info), std::cerr -> Error

    // Arguments: [project folder] [--renderer=vulkan|opengl] [--show-graphics-settings] [--trust-project] [--VR]   or   --vulkan-test
    //            --play <game.brickpak>   (a built game: also automatic when <this program's name>.brickpak is next to it)
    //            --key <64 hex digits> / --key-file <file>   (an encrypted game's key; also automatic: <name>.brickkey next to it)
    //            --benchmark <seconds>   (a built game, or the editor with a project open: runs that long with sync and
    //                                     the FPS limit off, then prints its frame times and closes)
    //            --size <width>x<height> (the window's size, default 1600x900)
    //            <project> --build-game [<folder>] [--windows] [--appimage] [--zip]   (builds the game like the Build window, then quits)
    std::string projectArg, rendererArg, playArchive, keyHex, keyFile;
    double benchmarkSeconds = 0.0;
    int windowW = 1600, windowH = 900;      // --size <width>x<height>
    bool buildGame = false, buildAppImage = false, buildZip = false;   // --build-game [folder] [--windows] [--appimage] [--zip]
    int buildTarget = 0;
    std::string buildOut;
    bool showGraphicsSettings = false, trustArg = false, vrArg = false;
    std::string launcherNotice;
    {
        std::filesystem::path exe(Platform::ExecutablePath());
        std::filesystem::path pak = exe.parent_path() / (exe.stem().string() + ".brickpak");
        std::error_code ec;
        if (std::filesystem::exists(pak, ec)) playArchive = pak.string();
    }
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--vulkan-test") {
            int result = RunVulkanTestWindow(argc, argv);
            Log::CloseFile();
            return result;
        }
        if (a.rfind("--renderer=", 0) == 0) rendererArg = a.substr(11);
        else if (a == "--show-graphics-settings") showGraphicsSettings = true;
        else if (a == "--trust-project") trustArg = true;     // you're vouching for the project given on the command line
        else if (a == "--VR" || a == "--vr") vrArg = true;     // use a VR headset (no headset: desktop mode)
        else if (a == "--play" && i + 1 < argc) playArchive = argv[++i];
        else if (a == "--key" && i + 1 < argc) keyHex = argv[++i];
        else if (a == "--key-file" && i + 1 < argc) keyFile = argv[++i];
        else if (a == "--launcher-notice" && i + 1 < argc) launcherNotice = argv[++i];   // shown over the game (e.g. "not sandboxed")
        else if (a == "--benchmark" && i + 1 < argc) benchmarkSeconds = std::max(1.0, std::atof(argv[++i]));
        else if (a == "--build-game") {
            buildGame = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') buildOut = argv[++i];
        }
#if defined(_WIN32)
        else if (a == "--windows") buildTarget = 0;            // (0 = a game for this OS, 1 = for the other one)
        else if (a == "--linux")   buildTarget = 1;
#else
        else if (a == "--windows") buildTarget = 1;
        else if (a == "--linux")   buildTarget = 0;
#endif
        else if (a == "--appimage") buildAppImage = true;
        else if (a == "--zip") buildZip = true;
        else if (a == "--size" && i + 1 < argc) {
            int w = 0, h = 0;
            if (std::sscanf(argv[++i], "%dx%d", &w, &h) == 2 && w >= 64 && h >= 64) { windowW = w; windowH = h; }
        }
        else if (a.rfind("--", 0) != 0 && projectArg.empty()) projectArg = a;
    }
    // ---- A built game: everything comes from its archive ----
    const bool player = !playArchive.empty();
    if (player) {
        std::string err;
        if (playArchive.rfind("apk:", 0) != 0) playArchive = std::filesystem::absolute(playArchive).string();   // Android: inside the APK
        // An encrypted game's key: from its launcher (--key), a key file (--key-file), or <game>.brickkey next to it
        {
            std::filesystem::path besides = std::filesystem::path(playArchive).replace_extension(".brickkey");
            std::error_code ec;
            if (keyHex.empty() && keyFile.empty() && std::filesystem::exists(besides, ec)) keyFile = besides.string();
            uint8_t key[Crypto::kKeySize];
            if (!keyHex.empty()) {
                if (!Crypto::FromHex(keyHex, key, sizeof(key))) { Log::Error("Can't start the game: --key needs the key as 64 hex digits"); return 1; }
                Files::SetArchiveKey(key);
            } else if (!keyFile.empty()) {
                if (!Crypto::ReadKeyFile(keyFile, key, err)) { Log::Error("Can't start the game: %s", err.c_str()); return 1; }
                Files::SetArchiveKey(key);
            }
            std::fill(std::begin(key), std::end(key), (uint8_t)0);
        }
        if (!Files::MountArchive(playArchive, err)) { Log::Error("Can't start the game: %s", err.c_str()); return 1; }
        ProjectSettings::Get().Load("Project.brick");                    // read from the archive
        // Players don't get the GPU debugging layers: an OpenGL debug context (synchronous messages) and the Vulkan
        // validation layer slow a game down a lot (the validation layer roughly halves the frame rate). For finding a
        // GPU problem in a built game: BRICK_GPU_MESSAGES=1 (and BRICK_VULKAN_VALIDATION=1 for the validation layer).
        {
            const char* want = std::getenv("BRICK_GPU_MESSAGES");
            ProjectSettings::Get().gpuMessages = want && std::atoi(want) != 0;
        }
        // Sandbox (Build window > Protection > Sandboxing, or Sandbox.on next to the game): from here on the game
        // may only write to its save folder. Windows starts a sandboxed copy of itself here and waits for it.
        bool sandboxed = false;
#if !defined(__ANDROID__)
        if (Sandbox::Wanted(ProjectSettings::Get().sandbox, Platform::ExecutablePath())) {
            std::string saveName = ProjectSettings::Get().productName.empty() ? std::string("Game") : ProjectSettings::Get().productName;
            for (char& c : saveName) if (!std::isalnum((unsigned char)c) && c != '-' && c != '_' && c != ' ') c = '_';
            std::string saveDir = (std::filesystem::path(Platform::UserConfigDirectory()) / "Saves" / saveName).string();
            std::error_code ec;
            std::filesystem::create_directories(saveDir, ec);
            bool relaunched = false;
            int exitCode = 0;
            std::string why;
            // VR is the one thing the sandbox lets through - only for games built with Include VR Libraries
            // (without them it's the strict sandbox, even with --VR)
            bool vr = ProjectSettings::Get().includeVR;
            sandboxed = Sandbox::Enter(std::filesystem::path(Platform::ExecutablePath()).parent_path().string(), saveDir, vr, argc, argv,
                                       relaunched, exitCode, why);
            if (relaunched) { Log::CloseFile(); return exitCode; }     // the sandboxed copy ran the game
            if (!sandboxed) {
                if (!launcherNotice.empty()) launcherNotice += "\n";
                launcherNotice += "This computer can't sandbox the game (" + why + "), so it runs with your normal rights.";
            }
        }
#endif
        if (!Project::OpenGame(ProjectSettings::Get().productName, err)) { Log::Error("%s", err.c_str()); return 1; }
        Audio::Init();                     // (the sound device connects in the background while the game loads)
        // Graphics quality: Settings.json in the save folder (made by the launcher from this PC's hardware on the
        // first start, or from Project Settings > Quality). Triple buffering, FPS limit and texture filtering apply from here.
        if (sandboxed) Log::Info("Sandbox: on - the game can only write to its save folder");
        Quality::Load(ProjectSettings::Get().qualityPoints);
        ProjectSettings& ps = ProjectSettings::Get();
        const QualityLevel& q = Quality::Get();
        ps.vsync = ps.vsync && q.vsync;          // (quality only turns things down: off in Project Settings is off in the game)
        if (q.frameRateLimit > 0 && (!ps.limitFrameRate || q.frameRateLimit < ps.frameRateLimit)) { ps.limitFrameRate = true; ps.frameRateLimit = q.frameRateLimit; }
        ps.useAnisotropic = ps.useAnisotropic && q.anisotropic;
    }
    if (!player) Project::BuiltInTemplatesDirectory();   // first start: unpack the built-in project templates next to the editor
    if (!player && !projectArg.empty() && Project::IsProjectFolder(projectArg))
        ProjectSettings::Get().Load((std::filesystem::path(projectArg) / "Project.brick").string());   // e.g. Wayland/X11 choice

    // Project Settings > Graphics API picks the renderer (--renderer=... overrides it for this run).
    // If Vulkan can't start here, the editor runs on OpenGL instead and the Logs say why.
    GraphicsBackend backend = ProjectSettings::Get().graphicsApi == GraphicsAPI::Vulkan ? GraphicsBackend::Vulkan : GraphicsBackend::OpenGL;
    if (rendererArg == "vulkan") backend = GraphicsBackend::Vulkan;
    else if (rendererArg == "opengl") backend = GraphicsBackend::OpenGL;
#if defined(__ANDROID__)
    backend = GraphicsBackend::Vulkan;                  // Android games draw with Vulkan (no desktop OpenGL there)
#endif
    // VR: find the headset before the GPU starts (the headset's runtime decides how the GPU starts)
#if defined(__ANDROID__)
    vrArg = vrArg || ProjectSettings::Get().includeVR;   // a VR game on a headset (a phone has no runtime: desktop mode)
#endif
    XR::Start(vrArg, backend);
    std::unique_ptr<GraphicsDevice> device = GraphicsDevice::Create(backend);
    Window window;
    const std::string title = player ? ProjectSettings::Get().productName : std::string("Brick Engine");
    bool started = window.Create(title, windowW, windowH, ProjectSettings::Get(), *device) &&
                   device->Init(window.Handle(), ProjectSettings::Get());
#if defined(__ANDROID__)
    if (!started) { Log::Error("This phone can't run the game: it needs Vulkan 1.1 (Android 11+ phones normally have it)."); return 1; }
#endif
    if (!started && backend == GraphicsBackend::Vulkan) {
        Log::Warn("Vulkan didn't start on this PC (see the messages above) - using OpenGL instead.");
        device->Shutdown();
        window.Destroy();
        backend = GraphicsBackend::OpenGL;
        XR::Shutdown();                                  // VR again, for OpenGL this time
        XR::Start(vrArg, backend);
        device = GraphicsDevice::Create(backend);
        started = window.Create(title, windowW, windowH, ProjectSettings::Get(), *device) &&
                  device->Init(window.Handle(), ProjectSettings::Get());
    }
    if (!started) return 1;
    XR::GpuReady(window.Handle(), *device);
    GraphicsDevice::SetActive(device.get());           // scripts: GPU::API() / GPU.API()
    ProjectSettings::Get().MarkGraphicsInUse();        // Project Settings > Graphics: what Apply would change
    Log::Info("Renderer: %s on %s", device->Info().api.c_str(), device->Info().deviceName.c_str());

    // ---- Dear ImGui ----
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;               // set once a project is open (tmp/imgui.ini)
    float scale = window.ContentScale();
    LoadEditorFont(scale);
    ApplyEditorTheme(scale);
    if (backend == GraphicsBackend::Vulkan) {
        // ImGui's OpenGL backend draws the editor UI through the same Vulkan-backed function table
        ImGui_ImplGlfw_InitForOther(window.Handle(), true);
        imgl3wInit2([](const char* name) { return (GL3WglProc)VulkanGL::GetProc(name); });
    } else {
        ImGui_ImplGlfw_InitForOpenGL(window.Handle(), true);
    }
    ImGui_ImplOpenGL3_Init("#version 330");

    Launcher launcher;
    std::unique_ptr<EditorApp> app;
    static std::string iniPath;

    TrustPrompt trustPrompt;
    VersionPrompt versionPrompt;
    bool versionChecked = false;      // the project's version stamp has been looked at (asked once per opening)
    std::string relaunchProject;      // opened from the launcher with other graphics settings: start again on it
    auto startEditor = [&]() {
        // The window and GPU were made before the project was chosen. If its Graphics API / display server
        // differ from what's running, start the editor again directly on the project (like Apply).
        std::vector<std::string> waiting = ProjectSettings::Get().GraphicsChangesWaiting();
        if (!waiting.empty() && !buildGame) {          // (--build-game doesn't need the project's graphics settings)
            std::string list;
            for (size_t i = 0; i < waiting.size(); ++i) list += (i ? ", " : "") + waiting[i];
            Log::Info("This project uses other graphics settings (%s) - starting the editor again on it.", list.c_str());
            relaunchProject = Project::Directory();
            return;
        }
        // another editor version's project: ask about its engine files before anything is compiled
        if (!versionChecked && !buildGame) {          // (--build-game builds the project's files as they are)
            versionChecked = true;
            if (versionPrompt.Begin()) {
                window.SetTitle("Brick Engine - " + Project::Name() + " (other engine version)");
                return;
            }
        }
        iniPath = "tmp/imgui.ini";
        if (std::filesystem::exists(iniPath)) ImGui::LoadIniSettingsFromDisk(iniPath.c_str());
        io.IniFilename = iniPath.c_str();
        GraphicsDevice::ApplyVSync(ProjectSettings::Get().vsync);
        GraphicsDevice::SetFrameRateLimit(ProjectSettings::Get().FrameRateLimit());
        app = std::make_unique<EditorApp>();
        app->setVSync = [](bool on) { GraphicsDevice::ApplyVSync(on); };
        app->setTitle = [&window](const std::string& t) { window.SetTitle(t); };
        app->Init();
    };
    auto openProject = [&](const std::string& dir, bool vouched) -> bool {
        std::string err;
        versionChecked = false;
        if (!Project::Open(dir, err)) { Log::Error("%s", err.c_str()); return false; }
        if (vouched) Project::TrustCurrent();
        if (!Project::Trusted()) {          // ask first: nothing of the project's code is loaded yet
            Log::Warn("Project not opened on this PC before - asking whether to trust it.");
            window.SetTitle("Brick Engine - " + Project::Name() + " (not trusted yet)");
            trustPrompt.Begin();
            return true;
        }
        startEditor();
        return true;
    };
    if (player) {                     // straight into the game: no launcher, no trust prompt (you started this game)
        GraphicsDevice::ApplyVSync(ProjectSettings::Get().vsync);
        GraphicsDevice::SetFrameRateLimit(ProjectSettings::Get().FrameRateLimit());
        app = std::make_unique<EditorApp>();
        app->playerMode = true;
        app->startupNotice = launcherNotice;
        app->setVSync = [](bool on) { GraphicsDevice::ApplyVSync(on); };
        app->Init();
    }
    else if (!projectArg.empty() && openProject(projectArg, trustArg) && app && showGraphicsSettings) {   // after Project Settings > Graphics > Apply
        app->showSettings = true;
        app->settingsWindow.ShowPage(1);
    }
    if (buildGame) {                  // --build-game: build, then quit (exit code 0 = it worked)
        Watchdog::Stop();             // (no frames while it builds, that's no freeze)
        bool ok = app && app->buildWindow.BuildFromCommandLine(*app, buildOut, buildTarget, buildAppImage, buildZip);
        if (!app) std::printf("--build-game needs a project folder you trust (add --trust-project)\n");
        if (app) app->Shutdown();
        app.reset();
        Log::CloseFile();
        std::fflush(stdout);
        std::_Exit(ok ? 0 : 1);
    }

    // --benchmark: triple buffering and the FPS limit off; 2 s to settle, then every frame's time is kept
    Benchmark bench;
    if (benchmarkSeconds > 0.0) {
        bench.seconds = benchmarkSeconds;
        GraphicsDevice::ApplyVSync(false);
        GraphicsDevice::SetFrameRateLimit(0);
        Log::Info("Benchmark: %.0f s (after 2 s to settle), triple buffering and FPS limit off", benchmarkSeconds);
    }

    double last = glfwGetTime();
    while (true) {
        Watchdog::Beat();                                  // (a frame ended: the watchdog writes a report if these stop)
        Watchdog::Step("window events");
        window.PollEvents();
        if (window.ShouldClose()) {
            if (!app) break;
            window.SetShouldClose(false);
            app->RequestQuit();            // may ask "Save changes?" first
        }
        if (app && app->ShouldQuit()) break;
        if (!relaunchProject.empty()) break;

        double now = glfwGetTime();
        float dt = (float)(now - last);
        last = now;

        double tWork = glfwGetTime();                      // (where the frame's time goes: work / present / limit)
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();

        Watchdog::Step("the frame: update + draw");
        if (app) app->Frame(dt);
        else if (versionPrompt.active) {
            if (versionPrompt.Draw()) startEditor();
        }
        else if (trustPrompt.active) {
            int answer = trustPrompt.Draw();
            if (answer == 1) { Project::TrustCurrent(); Log::Info("Project trusted."); startEditor(); }
            else if (answer == 2) { Log::Info("Project not opened."); window.SetTitle("Brick Engine"); }
        }
        else if (launcher.Draw()) openProject(launcher.chosenProject, false);

        Watchdog::Step("the frame: the UI");
        ImGui::Render();
        double tPresent = glfwGetTime();
        Watchdog::Step("present: handing the frame to the screen");
        if (device->BeginFrame()) {
            int w, h;
            window.GetFramebufferSize(w, h);
            glViewport(0, 0, w, h);
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            device->EndFrame();
        }
        // Project Settings > Graphics > FPS Limit (or a script's GPU::SetFrameRateLimit): games and Play mode
        double tLimit = glfwGetTime();
        Watchdog::Step("FPS limit: waiting for the next frame");
        if (bench.seconds > 0.0) { if (app && bench.Frame(glfwGetTime())) break; }   // (the editor: once the project is open)
        else GraphicsDevice::WaitForNextFrame(app && (app->playerMode || app->IsPlaying()));
        if (app) app->NoteFrameTimes(tPresent - tWork, tLimit - tPresent, glfwGetTime() - tLimit);
    }

    Watchdog::Step("closing");
    // Project Settings > Graphics > Apply: start again on the same project once everything is closed
    bool restart = app && app->ShouldRestart();
    std::string restartProject = restart ? Project::Directory() : "";

    if (app) app->Shutdown();
    app.reset();
    SceneRenderer::Shutdown();
    Audio::Shutdown();
    Assets::Shutdown();
    DebugDraw::Shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    GraphicsDevice::SetActive(nullptr);
    XR::Shutdown();
    device->Shutdown();
    window.Destroy();
    if (!relaunchProject.empty() && !Platform::LaunchProcess(Platform::ExecutablePath(), { relaunchProject }))
        Log::Error("Couldn't start the editor again - start it on %s yourself.", relaunchProject.c_str());
    if (restart) {
        Log::Info("Restarting the editor to apply the graphics settings...");
        if (!Platform::LaunchProcess(Platform::ExecutablePath(), { restartProject, "--show-graphics-settings" }))
            Log::Error("Couldn't start the editor again - start it yourself, the settings are saved.");
    }
    Log::Info(player ? "Game closed normally." : "Editor closed normally.");
    Watchdog::Stop();
    Log::CloseFile();
    return 0;
}
