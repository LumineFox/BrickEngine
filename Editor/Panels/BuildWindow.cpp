// Build window (Build > Build Game...): makes a standalone game from the project.
//
//   1. compiles Plugins + scripts in Release (tmp/GameBuild, separate from the editor's Debug build)
//   2. packs Assets/, Shaders/, Project.brick and the compiled code into <Game>.brickpak
//   3. copies the player (the engine in game mode - it runs a game when a .brickpak with its name sits next
//      to it) plus the libraries it needs into the output folder
//
// Targets: this computer's OS, or the other one -
//   Linux -> Windows: MinGW (sudo apt install mingw-w64). The Windows player is build/windows/BrickEditor.exe
//                     (made with "make TARGET=windows", or by the first Windows build here).
//   Windows -> Linux: WSL with g++ and make inside it. The Linux player is build/linux/BrickEditor.
//
// Bundled with every game so it runs with nothing installed: the shader compiler, GLFW, the MinGW runtime
// (Windows) and - when the game has videos or non-WAV sounds - the engine's small ffmpeg / ffprobe
// (ThirdParty/ffmpeg/bin, made by ThirdParty/ffmpeg/build.sh).
// Linux games can be packed into one <Game>-x86_64.AppImage: the AppImage runtime (ThirdParty/appimage) with a
// squashfs image of the game folder appended (needs mksquashfs: sudo apt install squashfs-tools).
//
// The archive is read on demand from memory when the game runs and its code is loaded from memory,
// so nothing of the game is unpacked to disk - ready for encryption later (entry flags are reserved).
#include "Zip.h"
#include "EditorApp.h"
#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include "Project/GameModule.h"
#include "Platform/Platform.h"
#include "Scripting/LuaApi.h"
#include "Core/Files.h"
#include "Core/Png.h"
#include "Core/Crypto.h"
#include "Android/Apk.h"
#include "Android/AndroidManifest.h"
#include "Android/AndroidSdk.h"
#include "Core/Log.h"
#include "Platform/WindowIcon.h"
#include "Media/Media.h"
#include "imgui.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <map>
#include <ctime>
#include <sstream>
#include <cctype>
#include <thread>
#include <algorithm>
#include <array>

namespace fs = std::filesystem;

namespace BE {

namespace {
    const char* kSteps[] = { "", "Compiling the game code (Release)", "Packing the game archive", "Copying the player + libraries", "Done" };

    std::string GameFileName()
    {
        std::string name = ProjectSettings::Get().productName;
        if (!Files::CheckFileName(name).empty()) name = Project::Name();
        if (!Files::CheckFileName(name).empty()) name = "Game";
        return name;
    }

    // Project files that go into the archive: everything in Assets/ and Shaders/ except C++ sources
    // (they're compiled into the game code) and hidden files, plus Project.brick
    std::vector<std::pair<std::string, std::string>> CollectFiles(unsigned long long& bytes)
    {
        std::vector<std::pair<std::string, std::string>> files;
        bytes = 0;
        std::error_code ec;
        for (const char* root : { "Assets", "Shaders" }) {
            for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
                 it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                std::string name = it->path().filename().string();
                if (!name.empty() && name[0] == '.') { if (it->is_directory(ec)) it.disable_recursion_pending(); continue; }
                if (!it->is_regular_file(ec)) continue;
                std::string ext = it->path().extension().string();
                if (ext == ".cpp" || ext == ".cc" || ext == ".h" || ext == ".hpp" || ext == ".o" || ext == ".d" || ext == ".saving") continue;
                std::string rel = it->path().lexically_normal().generic_string();
                files.push_back({ rel, rel });
                bytes += it->file_size(ec);
            }
        }
        files.push_back({ "Project.brick", "Project.brick" });
        bytes += fs::file_size("Project.brick", ec);
        return files;
    }

    // Plugins copied from an older engine template read their files straight from the disk, so a built
    // game (whose files are in its archive) couldn't find materials / Lua scripts.
    std::vector<std::string> OutdatedPlugins()
    {
        std::vector<std::string> out;
        for (const char* f : { "Plugins/Rendering/Material.cpp", "Plugins/Scripting/LuaScript.cpp" }) {
            std::string text;
            if (Files::ReadAll(f, text) && text.find("Files::ReadAll") == std::string::npos) out.push_back(f);
        }
        return out;
    }

    bool CopyFile(const std::string& from, const std::string& to, std::string& error)
    {
        return Files::Copy(from, to, error);  // not std::filesystem's: see Files.h
    }

    // Does the game need ffmpeg? (videos and sounds other than WAV / GIF, which the engine reads itself)
    bool NeedsFfmpeg(const std::vector<std::pair<std::string, std::string>>& files)
    {
        auto listed = [](const char* list, const std::string& ext) {
            std::string l = std::string(list) + ";";
            return !ext.empty() && l.find(ext + ";") != std::string::npos;
        };
        for (auto& f : files) {
            std::string ext = fs::path(f.first).extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == ".wav" || ext == ".gif") continue;
            if (listed(Media::AudioExtensions(), ext) || listed(Media::AnimationExtensions(), ext)) return true;
        }
        return false;
    }

    // Is the open project's C++ exactly the template's - the built-in plugins and sample scripts that
    // build/linux/Prebuilt was compiled from? Plugins.sources lists them: "<fnv-1a 64 hex> <size> <path>" per file
    // (everything under Plugins/, and the .cpp/.h/.hpp files under Assets/). why: what differs.
    bool PrebuiltMatches(const std::string& prebuiltDir, std::string& why)
    {
        std::error_code ec;
        std::string list;
        if (!fs::exists(prebuiltDir + "/Plugins.so", ec) || !Files::ReadAll(prebuiltDir + "/Plugins.sources", list)) {
            why = "no ready-made Linux plugins in build/linux/Prebuilt";
            return false;
        }
        std::map<std::string, std::string> expected;          // path -> "hash size"
        std::istringstream in(list);
        std::string hash, size, path;
        while (in >> hash >> size && std::getline(in >> std::ws, path)) expected[path] = hash + " " + size;
        auto fnv = [](const std::string& d) {
            unsigned long long h = 1469598103934665603ull;
            for (unsigned char c : d) { h ^= c; h *= 1099511628211ull; }
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%016llx", h);
            return std::string(buf);
        };
        auto isCode = [](const fs::path& p) { std::string e = p.extension().string(); return e == ".cpp" || e == ".h" || e == ".hpp"; };
        size_t seen = 0;
        for (const char* top : { "Plugins", "Assets" })
            for (auto it = fs::recursive_directory_iterator(top, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec || !it->is_regular_file(ec)) continue;
                if (std::string(top) == "Assets" && !isCode(it->path())) continue;
                std::string rel = it->path().generic_string(), data;
                auto e = expected.find(rel);
                if (e == expected.end()) { why = rel + " is new"; return false; }
                Files::ReadAll(rel, data);
                if (e->second != fnv(data) + " " + std::to_string(data.size())) { why = rel + " was changed"; return false; }
                ++seen;
            }
        if (seen != expected.size()) { why = "some of the template's C++ files were removed"; return false; }
        return true;
    }

    // A name safe for .desktop / icon file names
    std::string DesktopId(const std::string& name)
    {
        std::string id;
        for (char c : name) id += (std::isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '-';
        return id.empty() ? "game" : id;
    }

    std::string Size(unsigned long long b)
    {
        char buf[32];
        std::snprintf(buf, sizeof(buf), b > 1048576 ? "%.1f MB" : "%.0f KB", b > 1048576 ? b / 1048576.0 : b / 1024.0);
        return buf;
    }
}

BuildWindow::~BuildWindow() { if (m_thread.joinable()) m_thread.join(); }

static bool HostIsWindowsBuild() { return std::strcmp(Platform::Name(), "Windows") == 0; }

bool BuildWindow::BuildFromCommandLine(EditorApp& app, const std::string& outDir, int target, bool appImage, bool zip)
{
    std::string out = outDir.empty() ? Project::Directory() + "/Builds/" + (target == 1 ? (HostIsWindowsBuild() ? "Linux" : "Windows") : Platform::Name())
                                     : outDir;
    std::snprintf(m_out, sizeof(m_out), "%s", out.c_str());
    m_target = target;
    m_appImage = appImage;
    m_zip = zip;
    Start(app);
    if (m_thread.joinable()) m_thread.join();
    std::lock_guard<std::mutex> g(m_lock);
    for (const std::string& line : m_log) std::printf("%s\n", line.c_str());
    std::printf("%s\n", m_ok ? "Build succeeded" : "Build failed");
    std::fflush(stdout);
    return m_ok;
}

void BuildWindow::Log(const std::string& line)
{
    std::lock_guard<std::mutex> g(m_lock);
    m_log.push_back(line);
}

namespace {
    bool HostIsWindows() { return std::strcmp(Platform::Name(), "Windows") == 0; }

    // ---- Encrypted games ----
    // The project's game key lives in the project folder (never packed into a game) and is made on the first
    // encrypted build. Every build uses it, so a game's launcher or key file keeps fitting its later builds.
    const char* kProjectKeyFile = "GameKey.brickkey";

    bool ProjectKey(uint8_t* key, std::string& error)
    {
        if (Files::Exists(kProjectKeyFile)) return Crypto::ReadKeyFile(kProjectKeyFile, key, error);
        if (!Crypto::RandomBytes(key, Crypto::kKeySize)) { error = "the system gave no random numbers for a key"; return false; }
        if (!Files::WriteAtomic(kProjectKeyFile, Crypto::KeyFileText(key))) { error = std::string("can't write ") + kProjectKeyFile; return false; }
        BE::Log::Info("Made the project's game key: %s (keep it private)", kProjectKeyFile);
        return true;
    }

    // What a game's launcher does (Build window > Protection), written into its copy's slot
    struct LauncherSetup {
        bool keyBuiltIn = false, sandbox = false, pcLock = false, deleteOnFail = false, steam = false;
        uint32_t steamAppId = 0;
        std::string gamePath, saveName;      // <Game>_Data/<Game>[.exe], the save folder's name
    };

    // The save folder's name, as the game makes it (LuaApi::SaveFolder: the product name, odd characters as _)
    std::string SaveFolderName(std::string name)
    {
        for (char& c : name) if (!std::isalnum((unsigned char)c) && c != '-' && c != '_' && c != ' ') c = '_';
        return name;
    }

    // A copy of the launcher (Tools/GameLauncher/Launcher.cpp) with this game's details written into its slot
    bool MakeLauncher(const std::string& from, const std::string& to, const uint8_t* key, const LauncherSetup& setup, std::string& error)
    {
        std::string bin;
        if (!Files::ReadAll(from, bin)) { error = "no game launcher at " + from + " - build the engine again (make) to get it"; return false; }
        const std::string marker = "BRICK-LAUNCHER-SLOT-v2-8d41f6b3";
        size_t at = bin.find(marker);
        if (at == std::string::npos || bin.find(marker, at + 1) != std::string::npos || at + 512 > bin.size()) {
            error = from + " isn't a usable game launcher (build the engine again: make)";
            return false;
        }
        if (setup.gamePath.size() > 159) { error = "the game's name is too long for the launcher"; return false; }
        if (setup.saveName.size() > 95) { error = "the product name is too long for the launcher (95 characters at most)"; return false; }
        uint8_t mask[32];
        if (!Crypto::RandomBytes(mask, sizeof(mask))) { error = "the system gave no random numbers"; return false; }
        std::fill(bin.begin() + (std::ptrdiff_t)(at + 32), bin.begin() + (std::ptrdiff_t)(at + 512), '\0');
        for (int i = 0; i < 32; ++i) {
            bin[at + 32 + i] = (char)mask[i];
            bin[at + 64 + i] = (char)((setup.keyBuiltIn ? key[i] : 0) ^ mask[i]);
        }
        uint32_t flags = (setup.keyBuiltIn ? 1u : 0u) | (setup.sandbox ? 2u : 0u) | (setup.pcLock ? 4u : 0u) |
                         (setup.deleteOnFail ? 8u : 0u) | (setup.steam ? 16u : 0u);
        for (int i = 0; i < 4; ++i) {
            bin[at + 96 + i] = (char)((flags >> (8 * i)) & 0xff);
            bin[at + 100 + i] = (char)((setup.steamAppId >> (8 * i)) & 0xff);
        }
        std::copy(setup.gamePath.begin(), setup.gamePath.end(), bin.begin() + (std::ptrdiff_t)(at + 104));
        std::copy(setup.saveName.begin(), setup.saveName.end(), bin.begin() + (std::ptrdiff_t)(at + 264));
        if (!Files::WriteAtomic(to, bin)) { error = "can't write " + to; return false; }
        std::error_code ec;
        fs::permissions(to, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
        return true;
    }

    // Everything a build needs to know about where it's going
    struct Target {
        bool windows = false;                // the game is a Windows game
        bool wsl = false;                    // a Linux game built on Windows (prebuilt pieces, or WSL)
        bool toolsInWsl = false;             // dlltool / strip run inside WSL (Windows computer)
        std::string prebuiltDir;             // Linux game from Windows: build/linux/Prebuilt (built-in plugins, ready-made)
        std::string os, exeName, libExt, buildDir, objDir;
        std::string playerExe, playerDef;    // the player to copy (+ Windows: its export list)
        std::string makePlayer;              // command that builds the player if it's missing
        std::string cxx, dlltool, strip;     // tools ("" = the normal ones)
        std::string wslExe;
        std::vector<std::pair<std::string, std::string>> libs;   // file -> its name next to the game
        std::vector<std::pair<std::string, std::string>> ffmpeg; // the bundled ffmpeg / ffprobe for this OS
        std::string ffmpegBuild;             // how to make them if they're missing
        std::string mksquashfs, runtime;     // AppImage tools (Linux games built on Linux)
        std::string problem;                 // why this target can't be built here
    };

    // A ready-made library / tool: the engine's own in ThirdParty/, or (the editor-only download) next to that OS's player
    std::string Bundled(const std::string& engine, const std::string& inThirdParty, const Target& t)
    {
        std::error_code ec;
        std::string own = engine + "/ThirdParty/" + inThirdParty;
        if (fs::exists(own, ec)) return own;
        std::string beside = (fs::path(t.playerExe).parent_path() / fs::path(own).filename()).string();
        return fs::exists(beside, ec) ? beside : own;
    }
    // Is the engine's source here? (Without it there's nothing to compile the engine from: only ready-made players work)
    bool HaveEngineSource(const std::string& engine)
    {
        std::error_code ec;
        return fs::exists(engine + "/Makefile", ec) && fs::exists(engine + "/Engine/Core/Log.cpp", ec);
    }

    Target MakeTarget(int choice, const std::string& gameName)
    {
        Target t;
        bool host = HostIsWindows();
        t.windows = (choice == 0) ? host : !host;
        t.os = t.windows ? "Windows" : "Linux";
        t.exeName = gameName + (t.windows ? ".exe" : "");
        t.libExt = t.windows ? ".dll" : ".so";
        std::string engine = Project::EngineDirectory(), exeDir = Platform::ExecutableDirectory();
        std::error_code ec;
        std::string make = Platform::FindProgram(ProjectSettings::Get().EffectiveMakeCommand());
        unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
        {
            std::string ff = engine + "/ThirdParty/ffmpeg";
            t.ffmpegBuild = "git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git \"" + ff + "/src\" && sh \"" +
                            ff + "/build.sh\" " + (t.windows ? "windows" : "linux") + "   (needs nasm" + (t.windows ? " and mingw-w64)" : ")");
            if (!t.windows && !host) {
                t.mksquashfs = Platform::FindProgram("mksquashfs");
                t.runtime = engine + "/ThirdParty/appimage/runtime-x86_64";
            }
        }

        if (choice == 0 && !host) {                                      // Linux game on Linux
            t.buildDir = "tmp/GameBuild"; t.objDir = "tmp/GameObj";
            t.playerExe = Platform::ExecutablePath();
            t.strip = Platform::FindProgram("strip");
            if (fs::exists(fs::path(exeDir) / "libbrick_glslang.so", ec)) t.libs.push_back({ (fs::path(exeDir) / "libbrick_glslang.so").string(), "libbrick_glslang.so" });
            if (LuaApi::Load()) {
                std::string lua = Platform::LibraryPathOf((const void*)luaL_newstate);   // the loaded Lua function
                if (!lua.empty() && !fs::equivalent(lua, Platform::ExecutablePath(), ec)) t.libs.push_back({ lua, LuaApi::Source() });
            }
            std::string glfw = Platform::LibraryPathOf((const void*)&glfwInit);
            if (!glfw.empty() && !fs::equivalent(glfw, Platform::ExecutablePath(), ec)) t.libs.push_back({ glfw, "libglfw.so.3" });
        } else if (choice == 1 && !host) {                               // Windows game from Linux (MinGW)
            t.buildDir = "tmp/GameBuildWindows"; t.objDir = "tmp/GameObjWindows";
            t.cxx = Platform::FindProgram("x86_64-w64-mingw32-g++-posix");
            if (t.cxx.empty()) t.cxx = Platform::FindProgram("x86_64-w64-mingw32-g++");
            t.dlltool = Platform::FindProgram("x86_64-w64-mingw32-dlltool");
            t.strip = Platform::FindProgram("x86_64-w64-mingw32-strip");
            if (t.cxx.empty() || t.dlltool.empty())
                t.problem = "MinGW isn't installed - Debian/Ubuntu: sudo apt install mingw-w64   Arch: sudo pacman -S mingw-w64-gcc";
            std::string dir = engine + "/build/windows";
            t.playerExe = dir + "/BrickEditor.exe";
            t.playerDef = dir + "/BrickEditor.def";
            if (!fs::exists(t.playerExe, ec) && !HaveEngineSource(engine))
                t.problem = "The Windows player isn't in " + dir + " - it comes with the editor's download. Unzip it again, with everything in it.";
            else if (!make.empty())
                t.makePlayer = Platform::QuoteArg(make) + " -C " + Platform::QuoteArg(engine) + " TARGET=windows CONFIG=Release -j" + std::to_string(jobs);
            for (const char* d : { "brick_glslang.dll", "libstdc++-6.dll", "libgcc_s_seh-1.dll", "libwinpthread-1.dll", "libssp-0.dll" })
                t.libs.push_back({ dir + "/" + d, d });                  // made next to the player by its build
        } else if (choice == 0 && host) {                                // Windows game on Windows
            t.buildDir = "tmp/GameBuild"; t.objDir = "tmp/GameObj";
            t.playerExe = Platform::ExecutablePath();
            t.playerDef = exeDir + "/BrickEditor.def";
            std::string tc = engine + "/ThirdParty/toolchain/windows-x64/bin";
            if (ProjectSettings::Get().makeCommand.empty() && fs::exists(tc + "/dlltool.exe", ec)) {   // the engine's own compiler
                t.dlltool = tc + "/dlltool.exe";
                t.strip = tc + "/strip.exe";
            } else {                                                     // your own MinGW (Make Command / PATH)
                t.dlltool = Platform::FindProgram("dlltool");
                t.strip = Platform::FindProgram("strip");
                if (t.dlltool.empty())
                    t.problem = "The engine's Windows compiler is missing (ThirdParty/toolchain/windows-x64 - it comes with the "
                                "Windows download, or make it with ThirdParty/toolchain/get_windows_toolchain.sh).";
            }
            for (auto& e : fs::directory_iterator(exeDir, ec))
                if (e.path().extension() == ".dll" && e.path().filename() != "openxr_loader.dll")   // (VR: only with Include VR Libraries)
                    t.libs.push_back({ e.path().string(), e.path().filename().string() });
        } else {                                                         // Linux game from Windows
            // The Windows download has a ready-made Linux player (build/linux) and the built-in plugins already
            // compiled for Linux (build/linux/Prebuilt): projects using only those (and Lua) need no Linux tools.
            // Only a project with its own C++ needs WSL to compile it for Linux.
            t.wsl = true;
            t.buildDir = "tmp/GameBuildLinux"; t.objDir = "tmp/GameObjLinux";
            t.prebuiltDir = engine + "/build/linux/Prebuilt";
            t.wslExe = !Platform::UnderWine() && Platform::WslInstalled() ? Platform::FindProgram("wsl") : "";
            if (!t.wslExe.empty()) { t.toolsInWsl = true; t.strip = "strip"; }
            t.playerExe = engine + "/build/linux/BrickEditor";
            if (!t.wslExe.empty() && HaveEngineSource(engine))
                t.makePlayer = Platform::QuoteArg(t.wslExe) + " -e make -C " + Platform::QuoteArg(Platform::WslPath(engine)) + " TARGET=linux CONFIG=Release -j" + std::to_string(jobs);
            else if (!fs::exists(t.playerExe, ec))
                t.problem = "The Linux player isn't in build/linux - it comes with the Windows download of the engine.";
            t.libs.push_back({ Bundled(engine, "glslang/bin/linux-x64/libbrick_glslang.so", t), "libbrick_glslang.so" });
            if (fs::exists(engine + "/build/linux/libglfw.so.3", ec))
                t.libs.push_back({ engine + "/build/linux/libglfw.so.3", "libglfw.so.3" });
        }
        for (const char* tool : { "ffmpeg", "ffprobe" }) {
            std::string file = std::string(tool) + (t.windows ? ".exe" : "");
            t.ffmpeg.push_back({ Bundled(engine, std::string("ffmpeg/bin/") + (t.windows ? "windows-x64/" : "linux-x64/") + file, t), file });
        }
        return t;
    }
}

void BuildWindow::Start(EditorApp& app)
{
    if (m_running) return;
    if (m_target == 2) { StartAndroid(app); return; }
    if (m_thread.joinable()) m_thread.join();
    { std::lock_guard<std::mutex> g(m_lock); m_log.clear(); }
    m_done = m_ok = false;
    m_exe.clear();
    m_apk.clear();
    m_builtOther = (m_target == 1);
    if (app.sceneDirty) app.SaveScene();                 // the archive gets what's on disk

    // Looked up here: only the main thread may ask about loaded libraries
    std::string out = fs::absolute(m_out).lexically_normal().string();
    std::string name = GameFileName();
    Target t = MakeTarget(m_target, name);
    bool strip = m_strip;
    bool appImage = m_appImage && !t.windows && !t.wsl;
    const bool appImageAsked = appImage;
    bool zipIt = m_zip && (t.windows || !m_appImage || t.wsl);
    if (appImage && (t.mksquashfs.empty() || !fs::exists(t.runtime))) appImage = false;   // the window says why
    std::string validate;
    GameModule::MakeCommand("", validate);               // Project Settings checks (compiler, flags) apply to every target
    std::string engine = Project::EngineDirectory();
    // Protection (Project Settings, set here in the Build window): No Launcher = DRM-free, nothing encrypted.
    // A launcher = the game's files encrypted with the project's key, the key built into the launcher (1) or
    // not (2: a key file next to it, or --key / --key-file), plus its optional checks (sandbox, PC lock, Steam).
    const ProjectSettings& ps = ProjectSettings::Get();
    const bool useLauncher = ps.UsesLauncher();
    const bool encrypt = useLauncher;
    LauncherSetup setup;
    setup.keyBuiltIn = ps.launcherMode == 1;
    setup.sandbox = ps.sandbox;
    setup.pcLock = ps.pcLock;
    setup.deleteOnFail = ps.deleteOnFail && (ps.pcLock || ps.steamBuild);
    setup.steam = ps.steamBuild;
    setup.steamAppId = (uint32_t)std::max(0, ps.steamAppId);
    setup.gamePath = name + "_Data/" + t.exeName;
    setup.saveName = SaveFolderName(ps.productName);
    const bool keyFileNext = ps.launcherMode == 2 && ps.launcherKeyFile;
    std::string steamLib, steamProblem;
    if (useLauncher && setup.steam) {
        steamLib = ps.steamSdkFolder + (t.windows ? "/redistributable_bin/win64/steam_api64.dll" : "/redistributable_bin/linux64/libsteam_api.so");
        if (setup.steamAppId == 0) steamProblem = "Build for Steam: set your App ID in Project Settings > Steam";
        else if (ps.steamSdkFolder.empty() || !Files::Exists(steamLib))
            steamProblem = "Build for Steam: the Steam API isn't at " + (ps.steamSdkFolder.empty() ? std::string("(no SDK folder)") : steamLib) +
                           " - set Project Settings > Steam > Steamworks SDK Folder to the SDK's sdk folder";
    }
    if (useLauncher && setup.pcLock && appImage) {
        appImage = false;          // an AppImage is read-only: it couldn't remember its PC
        zipIt = m_zip;
    }
    std::array<uint8_t, Crypto::kKeySize> key {};
    std::string keyProblem;
    if (encrypt && !ProjectKey(key.data(), keyProblem)) keyProblem = "encryption: " + keyProblem;
    if (keyProblem.empty() && !steamProblem.empty()) keyProblem = steamProblem;
    const std::string keyFilePath = fs::absolute(kProjectKeyFile).string();
    const std::string launcherExe = (fs::path(t.playerExe).parent_path() / (t.windows ? "BrickLauncher.exe" : "BrickLauncher")).string();
    m_runArgs.clear();
    if (ps.launcherMode == 2 && !keyFileNext) m_runArgs = { "--key-file", keyFilePath };
    const int qualityPoints = ps.qualityPoints;
    const bool vulkanDefault = ProjectSettings::Get().graphicsApi == GraphicsAPI::Vulkan;

    m_running = true;
    m_step = 1;
    m_thread = std::thread([this, out, name, t, strip, appImage, appImageAsked, zipIt, validate, engine, encrypt, useLauncher, setup,
                            keyFileNext, steamLib, qualityPoints, key, keyProblem, keyFilePath, launcherExe, vulkanDefault]() {
        auto t0 = std::chrono::steady_clock::now();
        auto fail = [this](const std::string& why) { Log("FAILED: " + why); m_ok = false; m_done = true; m_running = false; };
        std::error_code ec;
        std::string err, output;
        if (!t.problem.empty()) return fail(t.problem);
        if (!keyProblem.empty()) return fail(keyProblem);
        if (appImageAsked && !appImage)
            Log("AppImage: off for this build - the PC lock needs a folder (an AppImage is read-only, so it couldn't remember its PC).");
        if (useLauncher && !fs::exists(launcherExe, ec))
            return fail("no game launcher at " + launcherExe + " - build the engine again (make" + (t.windows ? " TARGET=windows" : "") + ") to get it");
        if (!vulkanDefault)
            Log("Renderer: the game starts with OpenGL (Project Settings > Graphics API). Players can still pick Vulkan: "
                "start it with --renderer=vulkan.");
        if (validate.rfind("Project Settings", 0) == 0) return fail(validate);    // a bad Compiler / Make Command / flag
        Log("Target: " + t.os + (t.windows != HostIsWindows() ? (HostIsWindows() ? " (from Windows)" : " (cross-compiled)") : ""));
        // a tool + file paths for its command line (inside WSL: Linux paths)
        auto T = [&](const std::string& tool) { return t.toolsInWsl ? Platform::QuoteArg(t.wslExe) + " -e " + tool : Platform::QuoteArg(tool); };
        auto P = [&](const std::string& path) {
            return Platform::QuoteArg(t.toolsInWsl ? Platform::WslPath(fs::absolute(path).string()) : path);
        };
        auto run = [&](const std::string& cmd, bool showAll) -> bool {
            Log("$ " + cmd);
            int code = Platform::RunCommand(cmd, output);
            size_t shown = 0;
            for (size_t p = 0; p < output.size() && shown < 40;) {
                size_t e = output.find('\n', p);
                std::string line = output.substr(p, e == std::string::npos ? std::string::npos : e - p);
                if (showAll || code != 0 || line.find("warning") != std::string::npos || line.find("error") != std::string::npos) { Log(line); ++shown; }
                if (e == std::string::npos) break;
                p = e + 1;
            }
            return code == 0;
        };

        // ---- 0. the player for this OS (first time: build it) ----
        if (!fs::exists(t.playerExe, ec)) {
            if (t.makePlayer.empty()) return fail("no player at " + t.playerExe + " and no make to build it");
            Log("First " + t.os + " build: making the " + t.os + " player (the engine in game mode) - this takes a few minutes...");
            bool made = run(t.makePlayer, false);
            if (made && !fs::exists(t.playerExe, ec)) {
                // make worked but made no player: the engine's Makefile doesn't know this target (an old Makefile)
                size_t from = output.size(), lines = 0;
                while (from > 0 && lines < 8) { --from; if (output[from] == '\n') ++lines; }
                if (from < output.size()) Log(output.substr(from));
                return fail("make finished but made no " + t.playerExe + " - the engine's Makefile is out of date. "
                            "In the engine folder run:  mv Makefile.new Makefile   (if Makefile.new is there), then build again.");
            }
            if (!made) return fail("building the " + t.os + " player failed (see above)");
        }

        // ---- 1. game code, Release ----
        std::string vars = std::string("TARGET=") + (t.windows ? "windows" : "linux") + " CONFIG=Release BUILD=" + t.buildDir + " OBJ=" + t.objDir;
        if (t.windows) {
            // the game's DLLs import the engine from the game's own .exe name, not "BrickEditor.exe"
            fs::create_directories(t.buildDir, ec);
            // The linker's export list has a few compiler-made names with '.' in them (thread-local helpers)
            // that dlltool can't read - game code never uses those, so they're left out.
            std::string def;
            if (!Files::ReadAll(t.playerDef, def)) return fail("no export list next to the player (" + t.playerDef + ") - rebuild it with make TARGET=windows");
            std::istringstream in(def);
            std::string clean, line;
            while (std::getline(in, line)) {
                size_t b = line.find_first_not_of(" \t");
                std::string sym = b == std::string::npos ? "" : line.substr(b, line.find_first_of(" \t", b) - b);
                if (sym.find('.') == std::string::npos) clean += line + "\n";
            }
            std::string gameDef = t.buildDir + "/Game.def", implib = t.buildDir + "/libGame.a";
            if (!Files::WriteAtomic(gameDef, clean)) return fail("can't write " + gameDef);
            if (!run(T(t.dlltool) + " --input-def " + P(gameDef) + " --dllname " +
                     Platform::QuoteArg(t.exeName) + " --output-lib " + P(implib), false))
                return fail("couldn't make the import library for " + t.exeName);
            vars += " ENGINE_IMPLIB=" + implib;
        }
        // Linux game from Windows: the ready-made built-in plugins when the project's code is just those
        bool usePrebuilt = false;
        std::string prebuiltDir = t.prebuiltDir;            // the matching template's folder, once found
        if (!t.prebuiltDir.empty()) {
            std::string why;
            // build/linux/Prebuilt/<Template>/: one per built-in template; the first whose sources match this project
            std::vector<std::string> dirs;
            for (auto& e : fs::directory_iterator(t.prebuiltDir, ec)) if (e.is_directory(ec)) dirs.push_back(e.path().generic_string());
            std::sort(dirs.begin(), dirs.end());
            std::string own = t.prebuiltDir + "/" + ProjectSettings::Get().templateName;
            auto at = std::find(dirs.begin(), dirs.end(), own);
            if (at != dirs.end()) std::rotate(dirs.begin(), at, at + 1);            // its own template first
            if (dirs.empty()) dirs.push_back(t.prebuiltDir);
            for (const std::string& d : dirs) {
                std::string whyHere;
                if (PrebuiltMatches(d, whyHere)) { usePrebuilt = true; prebuiltDir = d; break; }
                if (why.empty()) why = whyHere;
            }
            if (!usePrebuilt) {
                if (t.wslExe.empty())
                    return fail("this project has its own C++ code (" + why + "), so building it for Linux from Windows needs WSL "
                                "to compile it: in PowerShell (as administrator) run  wsl --install , restart, then in Ubuntu run  "
                                "sudo apt install make g++ . Projects using only the built-in components and Lua "
                                "don't need it.");
                Log("Compiling the project's own C++ for Linux through WSL (" + why + ")");
            }
        }
        std::string cmd;
        if (usePrebuilt) {
            fs::create_directories(t.buildDir, ec);
            fs::remove(t.buildDir + "/GameScripts.so", ec);
            for (const char* lib : { "Plugins.so", "GameScripts.so" })
                if (fs::exists(prebuiltDir + "/" + lib, ec) && !Files::Copy(prebuiltDir + "/" + lib, t.buildDir + "/" + lib, err))
                    return fail(err);
            Log("Game code: the template's plugins and scripts, ready-made for Linux (no compiling needed)");
        } else if (!t.prebuiltDir.empty()) {
            std::string we = Platform::WslPath(engine);
            const ProjectSettings& s = ProjectSettings::Get();
            cmd = Platform::QuoteArg(t.wslExe) + " -e make -f " + Platform::QuoteArg(we + "/Tools/Project.mk") + " " +
                  Platform::QuoteArg("ENGINE_DIR=" + we) + " CXX=g++ " + vars;
            if (!s.extraFlags.empty()) cmd += " " + Platform::QuoteArg("EXTRA_FLAGS=" + s.extraFlags);
        } else {
            cmd = GameModule::MakeCommand(vars, err, t.cxx);
            if (cmd.empty()) return fail(err);
        }
        if (!usePrebuilt) {
            if (!run(cmd, false)) return fail("the game code didn't compile (see above)");
            Log("Game code compiled.");
        }

        // ---- 2. archive ----
        m_step = 2;
        unsigned long long dataBytes = 0;
        auto files = CollectFiles(dataBytes);
        std::string plugins = t.buildDir + "/Plugins" + t.libExt, scripts = t.buildDir + "/GameScripts" + t.libExt;
        if (!fs::exists(plugins, ec)) return fail("no " + plugins + " after compiling");
        files.push_back({ "Code/Plugins" + t.libExt, plugins });
        if (fs::exists(scripts, ec)) files.push_back({ "Code/GameScripts" + t.libExt, scripts });
        bool ffmpegNeeded = NeedsFfmpeg(files);
        fs::create_directories(out, ec);
        if (ec) return fail("can't create " + out + ": " + ec.message());
        // An AppImage is made from a folder (AppDir) with the game in usr/bin; otherwise the game goes straight to the output folder
        std::string appDir = fs::absolute("tmp/AppDir").string();
        std::string stage = out;
        if (appImage) {
            fs::remove_all(appDir, ec);
            stage = appDir + "/usr/bin";
            fs::create_directories(stage, ec);
            if (ec) return fail("can't create " + stage + ": " + ec.message());
        }
        // With a launcher, players start <Game> (the launcher) and the game itself goes into <Game>_Data
        const std::string gameDir = useLauncher ? (fs::path(stage) / (name + "_Data")).string() : stage;
        fs::remove_all(fs::path(stage) / (name + "_Data"), ec);                 // what an earlier build left behind
        fs::remove(fs::path(stage) / (name + ".brickkey"), ec);
        if (useLauncher) {
            fs::remove(fs::path(stage) / (name + ".brickpak"), ec);
            fs::create_directories(gameDir, ec);
            if (ec) return fail("can't create " + gameDir + ": " + ec.message());
        }
        std::string pak = (fs::path(gameDir) / (name + ".brickpak")).string();
        if (!Files::WriteArchive(pak, files, err, encrypt ? key.data() : nullptr)) return fail(err);
        Log("Packed " + std::to_string(files.size()) + " files (" + Size(dataBytes) + " of assets, plus the game code) into " +
            fs::path(pak).filename().string() + " (" + Size(fs::file_size(pak, ec)) + ")" + (encrypt ? ", encrypted with GameKey.brickkey" : ""));

        // ---- 3. player + libraries ----
        m_step = 3;
        std::string exe = (fs::path(gameDir) / t.exeName).string();
        if (!CopyFile(t.playerExe, exe, err)) return fail(err);
        fs::permissions(exe, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
        std::string o;
        if (strip && !t.strip.empty() && Platform::RunCommand(T(t.strip) + " --strip-debug " + P(exe), o) == 0)
            Log("Player: " + t.exeName + " (" + Size(fs::file_size(exe, ec)) + ", debug info removed)");
        else Log("Player: " + t.exeName + " (" + Size(fs::file_size(exe, ec)) + ")");
        // VR (Project Settings > Include VR Libraries): the OpenXR loader goes next to the game
        const bool vr = ProjectSettings::Get().includeVR;
        auto libs = t.libs;
        if (vr) {
            std::string os = t.windows ? "windows" : "linux";
            std::string loader = Bundled(engine, t.windows ? "openxr/bin/windows-x64/openxr_loader.dll" : "openxr/bin/linux-x64/libopenxr_loader.so.1", t);
            if (fs::exists(loader, ec)) libs.push_back({ loader, fs::path(loader).filename().string() });
            else Log("warning: the OpenXR loader for " + os + " isn't built, so the game can't use a headset - build it once with:  sh ThirdParty/openxr/build.sh " + os);
        }
        for (auto& l : libs) {
            if (!fs::exists(l.first, ec)) { Log("warning: " + l.first + " not found"); continue; }
            std::string to = (fs::path(gameDir) / l.second).string();
            if (!CopyFile(l.first, to, err)) { Log("warning: " + err); continue; }
            if (strip && t.windows && !t.strip.empty() &&            // MinGW's runtime DLLs ship with debug info (libstdc++: 26 MB -> 2 MB)
                Platform::RunCommand(T(t.strip) + " --strip-debug " + P(to), o) == 0)
                Log("Library: " + l.second + " (" + Size(fs::file_size(to, ec)) + ")");
            else Log("Library: " + l.second);
        }
        // ffmpeg / ffprobe: only for games with videos or non-WAV sounds (the engine reads WAV and GIF itself)
        bool ffmpegBundled = false;
        if (ffmpegNeeded) {
            bool have = true;
            for (auto& f : t.ffmpeg) have = have && fs::exists(f.first, ec);
            if (have) {
                for (auto& f : t.ffmpeg) {
                    std::string to = (fs::path(gameDir) / f.second).string();
                    if (!CopyFile(f.first, to, err)) { Log("warning: " + err); continue; }
                    fs::permissions(to, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
                    Log("Bundled: " + f.second + " (" + Size(fs::file_size(to, ec)) + ")");
                }
                CopyFile(engine + "/ThirdParty/ffmpeg/LICENSE.txt", (fs::path(gameDir) / "FFMPEG_LICENSE.txt").string(), err);
                CopyFile(engine + "/ThirdParty/ffmpeg/build.sh", (fs::path(gameDir) / "FFMPEG_BUILD.txt").string(), err);  // how it was built
                ffmpegBundled = true;
            } else {
                Log("warning: the game has videos / non-WAV sounds, but the engine's " + t.os + " ffmpeg hasn't been built, so it isn't "
                    "bundled - players would need ffmpeg installed. Build it once (a few minutes), then build the game again:");
                Log("    " + t.ffmpegBuild);
            }
        }
        bool glfwShipped = false;
        for (auto& l : t.libs) glfwShipped = glfwShipped || l.second == "libglfw.so.3";
        if (!t.prebuiltDir.empty() && !glfwShipped && !t.wslExe.empty()) {   // GLFW from inside WSL, next to the game
            std::string to = Platform::WslPath((fs::path(gameDir) / "libglfw.so.3").string());
            if (run(Platform::QuoteArg(t.wslExe) + " -e sh -c " + Platform::QuoteArg("cp -L \"$(ldconfig -p | awk '/libglfw.so.3 /{print $NF; exit}')\" \"$0\"") +
                    " " + Platform::QuoteArg(to), false)) Log("Library: libglfw.so.3");
            else Log("warning: couldn't copy GLFW from WSL - players need libglfw3 installed");
        }
        // ---- LICENSES.txt: the credits this game must carry (engine MIT + the libraries inside it) ----
        {
            auto file = [&](const std::string& rel) { std::string text; Files::ReadAll(engine + "/" + rel, text); return text; };
            std::string bar(78, '=');
            std::string lic =
                name + " - licenses of the software inside this game\n\n"
                "This game was made with Brick Engine. The game itself belongs to its creator; the texts below are the\n"
                "licenses of the engine and of the libraries built into this game, which ask to be included with it.\n";
            auto section = [&](const std::string& title, const std::string& note, const std::string& text) {
                lic += "\n" + bar + "\n" + title + "\n" + (note.empty() ? "" : note + "\n") + bar + "\n\n" + text + (text.empty() || text.back() == '\n' ? "" : "\n");
            };
            section("Brick Engine", "", file("LICENSE"));
            section("Dear ImGui", "https://github.com/ocornut/imgui", file("ThirdParty/imgui/LICENSE.txt"));
            section("ImGuizmo", "https://github.com/CedricGuillemet/ImGuizmo", file("ThirdParty/ImGuizmo/LICENSE"));
            section("GLM (used under the MIT License)", "https://github.com/g-truc/glm", file("ThirdParty/glm/copying.txt"));
            section("JSON for Modern C++ (nlohmann/json)", "https://github.com/nlohmann/json", file("ThirdParty/nlohmann/LICENSE.MIT"));
            section("Lua 5.4", "https://www.lua.org", file("ThirdParty/lua/LICENSE.txt"));
            section("glslang", "https://github.com/KhronosGroup/glslang (built without Bison files, optimizer or HLSL - the GPL text below doesn't apply)",
                    file("ThirdParty/glslang/LICENSE.txt"));
            section("Vulkan-Headers and Vulkan video headers", "https://github.com/KhronosGroup/Vulkan-Headers", file("ThirdParty/vulkan/LICENSE.txt"));
            section("GLFW", "https://www.glfw.org", file("ThirdParty/glfw/LICENSE.md"));
            if (t.windows)
                section("mingw-w64 runtime (start-up code, winpthreads)", "https://www.mingw-w64.org", file("ThirdParty/mingw-runtime/COPYING.mingw-w64.txt"));
            if (appImage)
                section("AppImage type2-runtime", "https://github.com/AppImage/type2-runtime", file("ThirdParty/appimage/LICENSE"));
            if (vr) {
                section("OpenXR loader (Khronos OpenXR-SDK 1.1.65)", "https://github.com/KhronosGroup/OpenXR-SDK - Apache License 2.0",
                        file("ThirdParty/openxr/LICENSE"));
                section("JsonCpp (inside the OpenXR loader)", "https://github.com/open-source-parsers/jsoncpp",
                        file("ThirdParty/openxr/src/external/jsoncpp/LICENSE"));
            }
            if (ffmpegBundled)
                section("FFmpeg", "",
                    "This software uses code of FFmpeg (https://ffmpeg.org) licensed under the LGPLv2.1.\n"
                    "ffmpeg / ffprobe are separate programs that the game runs to decode videos and sounds; they are\n"
                    "not linked into the game. They are the unmodified FFmpeg 7.1.1 source (git tag n7.1.1,\n"
                    "https://github.com/FFmpeg/FFmpeg), built as shown in FFMPEG_BUILD.txt.\n"
                    "Its license is in FFMPEG_LICENSE.txt.\n");
            Files::WriteAtomic((fs::path(stage) / "LICENSES.txt").string(), lic);
            if (stage != out) Files::WriteAtomic((fs::path(out) / "LICENSES.txt").string(), lic);   // next to the AppImage too
            Log("Credits: LICENSES.txt (engine + libraries inside the game)");
        }

        // ---- the launcher: its checks, and how the game gets its key ----
        if (useLauncher) {
            std::string launcher = (fs::path(stage) / t.exeName).string();
            if (!MakeLauncher(launcherExe, launcher, key.data(), setup, err)) return fail(err);
            std::string what = setup.keyBuiltIn ? "the key built in" : keyFileNext ? "the key file next to it" : "no key in the build";
            Log("Launcher: " + t.exeName + " starts " + name + "_Data/" + t.exeName + " (" + what + "); on the first start it rates the PC's "
                "hardware and writes Settings.json" + std::string(setup.pcLock ? ", PC lock" : "") +
                (setup.steam ? ", Steam ownership check (App ID " + std::to_string(setup.steamAppId) + ")" : "") +
                (setup.deleteOnFail ? ", deletes the game data if a check fails" : ""));
            exe = launcher;
            if (keyFileNext) {
                if (!Files::WriteAtomic((fs::path(stage) / (name + ".brickkey")).string(), Crypto::KeyFileText(key.data())))
                    return fail("can't write the key file next to the launcher");
                Log("Key file: " + name + ".brickkey next to the launcher (it must stay with it)");
            } else if (!setup.keyBuiltIn) {
                Log("No key in the build: start it with  --key-file \"" + keyFilePath + "\"  (or --key <the key>). Run the game below does that for you.");
            }
            if (setup.steam) {
                std::string to = (fs::path(stage) / fs::path(steamLib).filename()).string();
                if (!CopyFile(steamLib, to, err)) return fail(err);
                Log("Steam: " + fs::path(steamLib).filename().string() + " (from your Steamworks SDK) next to the launcher");
            }
        } else {
            Log("No launcher: DRM-free and not encrypted" + std::string(setup.sandbox ? ", sandboxed" : "") + ". Quality: " + std::to_string(qualityPoints) + " points (Project Settings > Quality) "
                "the first time it runs.");
        }

        std::string runName = appImage ? name + "-x86_64.AppImage" : t.exeName;
        std::string readme =
            name + "\n\nRun " + runName + (appImage ? " (make it executable first if needed: chmod +x).\n" : " (keep the files of this folder together).\n") +
            (useLauncher ? t.exeName + " is the game's launcher: it starts the game in " + name + "_Data. On the first start it checks\n"
                           "the PC's hardware and picks graphics settings to fit (Settings.json in the save folder - change them there).\n" : std::string()) +
            (keyFileNext ? name + ".brickkey is the game's key: keep it next to the launcher.\n" : std::string()) +
            (useLauncher && !setup.keyBuiltIn && !keyFileNext ? "The game's files are encrypted: start it with --key-file <its key file> (or --key <key>).\n" : std::string()) +
            (!setup.sandbox ? "Sandbox: create an empty file named Sandbox.on next to " + runName + " and the game may only write to its save folder.\n" : std::string()) +
            (setup.sandbox ? "The game runs in a sandbox: it can only write to its save folder.\n" : std::string()) +
            "The game's files are inside " + name + ".brickpak - it's read straight into memory while the game runs.\n" +
            "Graphics: it starts with " + (vulkanDefault ? "Vulkan (OpenGL if Vulkan isn't available)" : "OpenGL") +
            ". To choose, start it with --renderer=vulkan or --renderer=opengl.\n" +
            (t.windows ? "Saves and logs go to %APPDATA%\\BrickEngine\\Saves\\" + name + ".\n"
                       : "Saves and logs go to ~/.config/BrickEngine/Saves/" + name + ".\n") +
            (vr ? "VR: start it with --VR to play on a headset (" + std::string(t.windows ? name + "-VR.bat" : appImage ? runName + " --VR" : name + "-VR.sh") +
                  "); without a headset it plays with mouse + keyboard.\n" : std::string()) +
            "F3 in the game shows how much of it is in memory.\n"
            "LICENSES.txt: the licenses of the engine and libraries inside this game.\n" +
            (t.windows ? "Needs Windows 10 or newer with an OpenGL 3.3 / Vulkan graphics driver.\n"
                       : "Needs a Vulkan or OpenGL driver.\n");
        Files::WriteAtomic((fs::path(out) / "README.txt").string(), readme);
        if (setup.sandbox) Log("Sandbox: the game sandboxes itself when it starts (it may only write to its save folder)");
        // A PC-locked game says so up front (players should know before copying it to another computer)
        if (useLauncher && setup.pcLock) {
            std::string important =
                "IMPORTANT - " + name + "\n\n"
                "This game's launcher checks the PC it runs on and remembers the first PC it was started on.\n"
                "If it finds it's on a different PC, it won't start" +
                std::string(setup.deleteOnFail ? " and deletes the game's data" : "") + ", to prevent piracy.\n\n"
                "Replacing parts of your PC (graphics card, memory, drives) is fine. Reinstalling the operating system,\n"
                "or moving the game to another computer, counts as a different PC: install the game again from where\n"
                "you got it.\n" +
                std::string(setup.steam ? "\nIt also checks with Steam that your account owns the game, so start Steam first.\n" : "") +
                std::string(setup.sandbox ? "\nThe game runs in a sandbox: it can only write to its save folder.\n" : "");
            Files::WriteAtomic((fs::path(out) / "READ ME - IMPORTANT.txt").string(), important);
            Log("READ ME - IMPORTANT.txt: tells players about the PC lock");
        } else {
            fs::remove(fs::path(out) / "READ ME - IMPORTANT.txt", ec);
        }
        if (vr && !appImage) {                                    // a double-click way to start it in VR
            if (t.windows) Files::WriteAtomic((fs::path(out) / (name + "-VR.bat")).string(), "@echo off\r\nstart \"\" \"%~dp0" + t.exeName + "\" --VR %*\r\n");
            else {
                std::string sh = (fs::path(out) / (name + "-VR.sh")).string();
                Files::WriteAtomic(sh, "#!/bin/sh\n# Starts " + name + " on a VR headset (no headset: mouse + keyboard)\ncd \"$(dirname \"$0\")\"\nexec ./" + t.exeName + " --VR \"$@\"\n");
                fs::permissions(sh, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
            }
        }

        // ---- 4. AppImage: runtime + squashfs of the AppDir, in one file ----
        if (appImage) {
            std::string id = DesktopId(name);
            Files::WriteAtomic(appDir + "/AppRun",
                "#!/bin/sh\n# Starts the game inside this AppImage\nHERE=\"$(dirname \"$(readlink -f \"$0\")\")\"\n"
                "exec \"$HERE/usr/bin/" + t.exeName + "\" \"$@\"\n");
            fs::permissions(appDir + "/AppRun", fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                            fs::perms::others_read | fs::perms::others_exec, fs::perm_options::replace, ec);
            Files::WriteAtomic(appDir + "/" + id + ".desktop",
                "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=AppRun\nIcon=" + id + "\nCategories=Game;\nTerminal=false\n");
            Files::WriteAtomic(appDir + "/" + id + ".png", MakePng(WindowIcon::k64, 64, 64));
            fs::create_symlink(id + ".png", appDir + "/.DirIcon", ec);
            // Everyone must be able to read the image (it's mounted as root-owned): the editor itself creates
            // files private to you, so set normal permissions on the AppDir first
            using P = fs::perms;
            const P dirPerm = P::owner_all | P::group_read | P::group_exec | P::others_read | P::others_exec;
            fs::permissions(appDir, dirPerm, fs::perm_options::replace, ec);
            for (auto it = fs::recursive_directory_iterator(appDir, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (it->is_symlink(ec)) continue;
                if (it->is_directory(ec)) { fs::permissions(it->path(), dirPerm, fs::perm_options::replace, ec); continue; }
                bool exec = (it->status(ec).permissions() & P::owner_exec) != P::none;
                fs::permissions(it->path(), exec ? dirPerm : (P::owner_read | P::owner_write | P::group_read | P::others_read),
                                fs::perm_options::replace, ec);
            }
            std::string squash = fs::absolute("tmp/AppImage.squashfs").string();
            fs::remove(squash, ec);
            if (!run(Platform::QuoteArg(t.mksquashfs) + " " + Platform::QuoteArg(appDir) + " " + Platform::QuoteArg(squash) +
                     " -root-owned -noappend -comp zstd -quiet -no-progress", false))
                return fail("mksquashfs couldn't pack the game (see above)");
            std::string img = (fs::path(out) / runName).string();
            std::string runtime, body;
            if (!Files::ReadAll(t.runtime, runtime) || !Files::ReadAll(squash, body)) return fail("couldn't read the AppImage runtime / image");
            if (!Files::WriteAtomic(img, runtime + body)) return fail("couldn't write " + img);
            fs::permissions(img, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
            fs::remove(squash, ec);
            // the loose files of an earlier folder build would only confuse players: the AppImage has them all
            for (const std::string& f : { t.exeName, name + ".brickpak", std::string("libbrick_glslang.so"), std::string("libglfw.so.3"),
                                          std::string("liblua5.4.so.0"), std::string("ffmpeg"), std::string("ffprobe"), std::string("FFMPEG_LICENSE.txt"),
                                          std::string("libopenxr_loader.so.1"), name + "-VR.sh",
                                          name + ".brickkey" })
                fs::remove(fs::path(out) / f, ec);
            fs::remove_all(fs::path(out) / (name + "_Data"), ec);
            Log("AppImage: " + runName + " (" + Size(fs::file_size(img, ec)) + ") - one file, runs on most Linux systems");
            exe = img;
        }

        // ---- one .zip of the whole folder, to send to people ----
        if (zipIt && !appImage) {
            std::string zipPath = (fs::path(out) / (name + "-" + t.os + ".zip")).string();
            fs::remove(zipPath, ec);
            Log("Packing " + fs::path(zipPath).filename().string() + "...");
            if (!Zip::WriteFolder(out, name, zipPath, err)) return fail(err);
            Log("Zip: " + fs::path(zipPath).filename().string() + " (" + Size(fs::file_size(zipPath, ec)) + ") - send this one file; "
                "players unzip it and run " + t.exeName);
        }

        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        char done[128];
        std::snprintf(done, sizeof(done), "Built in %.1f s.", secs);
        Log(done);
        m_exe = exe;
        m_step = 4;
        m_ok = true;
        m_done = true;
        m_running = false;
    });
}

void BuildWindow::Draw(EditorApp& app, bool* open)
{
    if (!m_out[0]) {
        std::string def = Project::Directory() + "/Builds/" + Platform::Name();   // this OS first
        std::snprintf(m_out, sizeof(m_out), "%s", def.c_str());
    }
    ImGui::SetNextWindowSize(ImVec2(720, 520), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Build", open)) { ImGui::End(); return; }

    const ProjectSettings& s = ProjectSettings::Get();
    ImGui::SeparatorText("Game");
    ImGui::Text("Name: %s", GameFileName().c_str());
    ImGui::SameLine(); ImGui::TextDisabled("(Project Settings > General > Product Name)");
    ImGui::Text("Starts with: %s", s.startScene.c_str());
    if (!Files::Exists(s.startScene)) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "- not found!"); }
    ImGui::Text("Renderer: %s", s.graphicsApi == GraphicsAPI::Vulkan ? "Vulkan (falls back to OpenGL if unavailable)" : "OpenGL");
    if (s.graphicsApi != GraphicsAPI::Vulkan) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f),
            "This game will start with OpenGL. Players can still pick Vulkan when they start it: %s --renderer=vulkan  "
            "(and --renderer=opengl the other way). To start with Vulkan by default: Project Settings > Graphics > Graphics API = Vulkan.",
            GameFileName().c_str());
        ImGui::PopTextWrapPos();
    }

    ImGui::SeparatorText("Target");
    bool host = HostIsWindows();
    int before = m_target;
    ImGui::RadioButton(host ? "Windows (this PC)" : "Linux (this PC)", &m_target, 0);
    ImGui::SameLine();
    ImGui::RadioButton(host ? "Linux" : "Windows (cross-compile with MinGW)", &m_target, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Android (APK)", &m_target, 2);
    if (m_target != before) {                       // the default folder follows the target
        auto folder = [host](int t) { return std::string(t == 2 ? "Android" : (t == 0) == host ? "Windows" : "Linux"); };
        std::string oldDef = Project::Directory() + "/Builds/" + folder(before);
        if (oldDef == m_out) {
            std::string def = Project::Directory() + "/Builds/" + folder(m_target);
            std::snprintf(m_out, sizeof(m_out), "%s", def.c_str());
        }
    }
    if (m_target == 1) {
        Target t = MakeTarget(1, GameFileName());
        std::error_code ec;
        ImGui::PushTextWrapPos(0.0f);
        if (!t.problem.empty()) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", t.problem.c_str());
        else if (!fs::exists(t.playerExe, ec)) ImGui::TextDisabled("The first %s build also builds the %s player (a few minutes).", t.os.c_str(), t.os.c_str());
        else if (t.wsl)
            ImGui::TextDisabled("Uses the ready-made Linux player and built-in plugins - nothing to install. Only a project with its "
                                "own C++ code needs WSL to compile that for Linux (%s).", t.wslExe.empty() ? "not installed" : "installed");
        else ImGui::TextDisabled("%s player: %s", t.os.c_str(), t.playerExe.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::InputText("Output folder", m_out, sizeof(m_out));
    ImGui::SameLine();
    m_outPicker.Button("Browse...##out", m_out, sizeof(m_out), "Where to put the built game");
    {   // VR: the OpenXR loader (+ the headset entries of Android builds); off = smaller games without VR
        bool vr = ProjectSettings::Get().includeVR;
        if (ImGui::Checkbox("Include VR Libraries", &vr)) {
            ProjectSettings::Get().includeVR = vr;
            ProjectSettings::Get().Save("Project.brick");
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Puts the OpenXR loader in the game so it can run on a VR headset (start it with --VR; Quest games always\n"
                              "start in VR). Off: a smaller game without VR. Projects from the VR template have it on.\n"
                              "Also in Project Settings > General.");
    }
    if (m_target == 2) DrawAndroid(app);
    else {
    ImGui::Checkbox("Remove debug info from the player (smaller)", &m_strip);
    {
        Target cur = MakeTarget(m_target, GameFileName());
        if (!cur.windows) {
            if (cur.wsl) ImGui::TextDisabled("AppImage packaging is only available when building on Linux.");
            else {
                ImGui::Checkbox("Pack as one AppImage file (runs on most Linux systems)", &m_appImage);
                std::error_code ec;
                if (m_appImage && cur.mksquashfs.empty())
                    ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "Needs mksquashfs: sudo apt install squashfs-tools (Arch: sudo pacman -S squashfs-tools) - until then it's a folder.");
                else if (m_appImage && !fs::exists(cur.runtime, ec))
                    ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "The AppImage runtime is missing: %s", cur.runtime.c_str());
            }
        }
        if (cur.windows || cur.wsl || !m_appImage)
            ImGui::Checkbox("Also pack it into one .zip (to send to people)", &m_zip);
        std::error_code ec;
        ImGui::PushTextWrapPos(0.0f);
        if (!fs::exists(cur.ffmpeg[0].first, ec))
            ImGui::TextDisabled("Videos / non-WAV sounds: the engine's %s ffmpeg isn't built yet (sh ThirdParty/ffmpeg/build.sh, see docs/MANUAL.md) - games with them would need ffmpeg installed.", cur.os.c_str());
        ImGui::PopTextWrapPos();
    }

    ImGui::SeparatorText("Protection");
    {
        ProjectSettings& ps = ProjectSettings::Get();
        std::string game = GameFileName();
        bool changed = false;
        const char* modes[] = { "No Launcher (DRM-free)", "Launcher (keys built in)", "Launcher (without keys built in)" };
        ImGui::SetNextItemWidth(300);
        changed |= ImGui::Combo("Launcher", &ps.launcherMode, modes, 3);
        ImGui::PushTextWrapPos(0.0f);
        if (ps.launcherMode == 0) {
            ImGui::TextDisabled("Players start %s directly: nothing is encrypted and nothing is checked. The game doesn't rate each PC's "
                                "hardware - it uses Project Settings > Quality > Default Points (%d). No PC lock or Steam check.",
                                game.c_str(), ps.qualityPoints);
        } else {
            ImGui::TextDisabled("Players start %s, the launcher. It encrypts the game's files with the project's key, rates the PC's hardware "
                                "on the first start (quality points -2 .. 10, written to Settings.json), then starts %s_Data/%s.",
                                game.c_str(), game.c_str(), game.c_str());
            if (ps.launcherMode == 1)
                ImGui::TextDisabled("The key is inside the launcher - the strictest choice, for stores with no DRM of their own (Epic, itch.io ...). "
                                    "GOG doesn't accept games with DRM, and Amazon Luna streams from cloud PCs: leave the PC lock off there.");
            else {
                changed |= ImGui::Checkbox(("Key file next to the launcher (" + game + ".brickkey)").c_str(), &ps.launcherKeyFile);
                ImGui::TextDisabled(ps.launcherKeyFile ? "Anyone with the folder can open the files - handy for testing and DRM-free stores."
                                                       : "Nothing in the build opens it: start it with --key-file <key file> (or --key <key>), e.g. "
                                                         "from your own launcher or store. Run the game does this for you.");
            }
            ImGui::Indent();
            changed |= ImGui::Checkbox("Build for Steam (Steamworks SDK)", &ps.steamBuild);
            if (ps.steamBuild) {
                std::string lib = ps.steamSdkFolder + "/redistributable_bin/" + (m_target == 0 ? (HostIsWindows() ? "win64/steam_api64.dll" : "linux64/libsteam_api.so")
                                                                                               : (HostIsWindows() ? "linux64/libsteam_api.so" : "win64/steam_api64.dll"));
                if (ps.steamAppId <= 0 || ps.steamSdkFolder.empty() || !Files::Exists(lib))
                    ImGui::TextColored(ImVec4(1, 0.6f, 0.35f, 1), "Set your App ID and the Steamworks SDK folder in Project Settings > Steam (download the SDK from "
                                       "partner.steamgames.com - its license is between you and Valve).");
                else
                    ImGui::TextDisabled("App ID %d: the launcher checks that the player's Steam account owns the game, and the Steam API library goes next to it.", ps.steamAppId);
            }
            changed |= ImGui::Checkbox("PC lock (remember the first PC)", &ps.pcLock);
            ImGui::TextDisabled(ps.pcLock ? "On another PC the game won't start; it comes with READ ME - IMPORTANT.txt saying so. Linux games become a folder "
                                            "(an AppImage is read-only and couldn't remember its PC). A copy made before its first start still works anywhere."
                                          : "Off: the game can be moved between PCs.");
            ImGui::BeginDisabled(!ps.pcLock && !ps.steamBuild);
            changed |= ImGui::Checkbox("Delete files if checks fail", &ps.deleteOnFail);
            ImGui::EndDisabled();
            if (ps.deleteOnFail && (ps.pcLock || ps.steamBuild))
                ImGui::TextColored(ImVec4(1, 0.55f, 0.35f, 1), "A failed PC lock or Steam check deletes the game's data pack (never saves). Honest players "
                                   "who reinstall Windows lose it too, and antivirus programs may distrust programs that delete files.");
            ImGui::Unindent();

            std::error_code ec;
            bool haveKey = fs::exists(kProjectKeyFile, ec);
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "Key: %s in the project folder%s - keep it private (don't share or upload it; "
                               "new projects' .gitignore leaves it out). Every build uses it, so launchers and key files keep fitting new builds.",
                               kProjectKeyFile, haveKey ? "" : " (made on the first launcher build)");
            if (haveKey) {
                if (ImGui::SmallButton("Show the key file")) Platform::OpenExternally(Project::Directory());
                ImGui::SameLine();
                if (ImGui::SmallButton("Make a new key...")) m_confirmNewKey = true;
                if (m_confirmNewKey) {
                    ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "Builds made with the old key won't open with the new one.");
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Make it")) {
                        std::time_t now = std::time(nullptr);
                        char stamp[32];
                        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&now));
                        std::string old = std::string("GameKey.old-") + stamp + ".brickkey";
                        fs::rename(kProjectKeyFile, old, ec);                          // kept, in case old builds still need it
                        uint8_t k[Crypto::kKeySize];
                        std::string err;
                        if (ProjectKey(k, err)) BE::Log::Info("New game key made; the old one is kept as %s", old.c_str());
                        else BE::Log::Error("%s", err.c_str());
                        m_confirmNewKey = false;
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Cancel")) m_confirmNewKey = false;
                }
            }
        }
        // Sandboxing: the game does it itself as it starts, so it's here for every choice
        changed |= ImGui::Checkbox("Sandboxing", &ps.sandbox);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The game sandboxes itself as it starts: it can read and run its own files and the system's, but write only\n"
                              "to its save folder - so its code (or a mod's, or anything it downloads in multiplayer) can't change the rest\n"
                              "of the computer. Linux: Landlock (kernel 5.13+). Windows: AppContainer. The network stays on.\n"
                              "A computer that can't sandbox still runs the game, with a warning.");
        ImGui::TextDisabled(ps.sandbox ? "The game may only write to its save folder (Linux: Landlock, Windows: AppContainer)."
                                       : "Off: players can still turn it on with an empty file named Sandbox.on next to the game.");
        ImGui::PopTextWrapPos();
        if (changed) ps.Save("Project.brick");
    }

    }   // not Android

    std::vector<std::string> outdated = OutdatedPlugins();
    if (!outdated.empty()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.35f, 1.0f));
        ImGui::TextWrapped("These Plugins files come from an older engine version and read files only from the disk, "
                           "so a built game couldn't load materials / Lua scripts from its archive:");
        ImGui::PopStyleColor();
        for (auto& f : outdated) ImGui::BulletText("%s", f.c_str());
        if (ImGui::Button("Update them from the engine template (old ones kept as .bak)")) {
            for (auto& f : outdated) {
                std::string err;
                fs::path templ = fs::path(Project::ProjectTemplateDirectory()) / f;
                if (!Files::Copy(f, f + ".bak", err) || !Files::Copy(templ.string(), f, err))
                    BE::Log::Error("Couldn't update %s: %s", f.c_str(), err.c_str());
            }
            app.Recompile();
        }
    }

    ImGui::Spacing();
    ImGui::BeginDisabled(m_running);
    if (ImGui::Button(m_running ? "Building..." : "Build", ImVec2(160, 0))) Start(app);
    ImGui::EndDisabled();
    if (m_done && m_ok && !m_apk.empty()) {         // Android: on a phone plugged in with USB debugging
        ImGui::SameLine();
        ImGui::BeginDisabled(m_running || Android::AdbPath().empty());
        if (ImGui::Button("Install on phone", ImVec2(150, 0))) InstallOnPhone();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Open folder")) Platform::OpenExternally(m_out);
    }
    else if (m_done && m_ok) {
        ImGui::SameLine();
        if (!m_builtOther) {                 // a game for the other OS is tested there
            if (ImGui::Button("Run the game", ImVec2(140, 0))) Platform::LaunchProcess(m_exe, m_runArgs);
            ImGui::SameLine();
        }
        if (ImGui::Button("Open folder")) Platform::OpenExternally(m_out);
    }
    if (m_running) { ImGui::SameLine(); ImGui::TextDisabled("%d/3  %s", (int)m_step, kSteps[m_step]); }
    else if (m_done) { ImGui::SameLine(); ImGui::TextColored(m_ok ? ImVec4(0.5f, 0.9f, 0.5f, 1) : ImVec4(1, 0.5f, 0.4f, 1), m_ok ? "Build succeeded" : "Build failed"); }

    ImGui::Spacing();
    ImGui::BeginChild("##buildlog", ImVec2(0, 0), ImGuiChildFlags_Borders);
    {
        std::lock_guard<std::mutex> g(m_lock);
        for (auto& l : m_log) {
            bool bad = l.rfind("FAILED", 0) == 0 || l.find("error") != std::string::npos;
            if (bad) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", l.c_str());
            else ImGui::TextWrapped("%s", l.c_str());
        }
        if (m_running && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20) ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::End();
}

// =============================================================================
//  Android (Target: Android) - a signed APK, built without Google's Java tools
//
//  1. the engine for Android (build/android/<abi>/libBrickEngine.so: Tools/Android.mk, first time only)
//  2. the project's C++ for Android (Tools/Project.mk TARGET=android -> libPlugins.so: Plugins + scripts in one)
//  3. the game's archive (assets/game.brickpak, stored + aligned so the game maps it straight from the APK)
//  4. AndroidManifest.xml (Editor/Android/AndroidManifest.cpp), the APK, its v2 signature (Editor/Android/Apk.cpp)
//  Google's NDK is needed for 1 and 2: it's downloaded only after the user accepted its license, and the
//  build stops for the license page whenever this user hasn't accepted it on this computer.
// =============================================================================
namespace {
    const char* kAbis[] = { "arm64-v8a", "x86_64" };
    const char* kTriples[] = { "aarch64-linux-android", "x86_64-linux-android" };

    std::string NdkClang(const std::string& ndk)
    {
        bool win = HostIsWindows();
        return ndk + "/toolchains/llvm/prebuilt/" + (win ? "windows-x86_64" : "linux-x86_64") + "/bin/clang++" + (win ? ".exe" : "");
    }

    // make, and on Windows the engine's own (with its shell tools first in PATH, as for compiling plugins)
    std::string MakeProgram(const std::string& engine)
    {
        if (HostIsWindows()) {
            std::string tc = engine + "/ThirdParty/toolchain/windows-x64/bin";
            std::error_code ec;
            if (fs::exists(tc + "/mingw32-make.exe", ec)) { Platform::PrependToPath(tc); return tc + "/mingw32-make.exe"; }
        }
        return Platform::FindProgram(ProjectSettings::Get().EffectiveMakeCommand());
    }

    bool LoadOrMakeKey(const std::string& path, bool make, const std::string& name, const std::string& org,
                       Android::RsaKey& key, Android::Bytes& cert, std::string& error)
    {
        std::string text;
        if (Files::ReadAll(path, text)) return Android::ReadKeyPem(text, key, cert, error);
        if (!make) { error = "no signing key at " + path; return false; }
        if (!Android::GenerateRsaKey(key, 2048, error)) return false;
        cert = Android::SelfSignedCertificate(key, name, org, 30);       // Google Play wants 25+ years
        std::error_code ec;
        fs::create_directories(fs::path(path).parent_path(), ec);
        if (!Files::WriteAtomic(path, Android::KeyPem(key, cert))) { error = "can't write " + path; return false; }
        return true;
    }
    std::string DebugKeyPath() { return Platform::UserConfigDirectory() + "/android-debug-key.pem"; }
}

void BuildWindow::DrawAndroid(EditorApp& app)
{
    (void)app;
    if (!m_sdk) m_sdk = std::make_unique<Android::SdkSetup>();
    const ProjectSettings& s = ProjectSettings::Get();
    ImGui::PushTextWrapPos(0.0f);
    {   // (say it before a 1 GB download, not after it)
        std::error_code ec;
        const std::string engine = Project::EngineDirectory();
        if (!HaveEngineSource(engine) && !fs::exists(engine + "/build/android", ec))
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "This is the editor-only download. Android games are built with the full engine folder: the "
                                                                "engine itself has to be compiled for Android, and its source isn't here.");
    }
    std::string ndk = Android::NdkDirectory();
    Android::SdkSetup::State st = m_sdk->state();
    if (ndk.empty() || st == Android::SdkSetup::State::Installing || st == Android::SdkSetup::State::Fetching) {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "Android games need Google's Android NDK (the compiler for Android, about 1 GB).");
        ImGui::TextDisabled("Nothing is downloaded until you've read and accepted its license. It goes to %s.", Android::SdkDirectory().c_str());
        if (st == Android::SdkSetup::State::Idle || st == Android::SdkSetup::State::Failed || st == Android::SdkSetup::State::Done) {
            if (ImGui::Button("Set up Android...")) m_sdk->FetchPlan();
        }
        if (st == Android::SdkSetup::State::NeedsLicense && !m_licenseOpen) {     // the plan is ready: show its license
            m_licenseShown = m_sdk->licenses;
            m_licenseFor = 0;
            m_licenseTicked = false;
            m_licenseOpen = true;
        }
        if (st == Android::SdkSetup::State::Installing) ImGui::ProgressBar(m_sdk->Progress(), ImVec2(-1, 0));
        std::string status = m_sdk->Status();
        if (!status.empty()) {
            if (st == Android::SdkSetup::State::Failed) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "%s", status.c_str());
            else ImGui::TextDisabled("%s", status.c_str());
        }
    } else {
        ImGui::TextDisabled("Android NDK: %s", ndk.c_str());
        std::vector<Android::SdkLicense> lic = Android::InstalledLicenses();
        if (!Android::AllAccepted(lic)) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.35f, 1.0f), "Its license will be shown when you build.");
    }
    ImGui::Text("App id: %s   Version %s (%d)", s.AndroidPackage().c_str(), s.androidVersionName.c_str(), s.androidVersionCode);
    ImGui::SameLine(); ImGui::TextDisabled("(Project Settings > Android)");
    ImGui::RadioButton("Phones (arm64-v8a)", &m_androidAbi, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Emulator / x86_64", &m_androidAbi, 1);
    ImGui::RadioButton("Debug key (for testing)", &m_androidKey, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Release key file", &m_androidKey, 1);
    if (m_androidKey == 1) {
        ImGui::InputText("Key file (.pem)", m_androidKeyPath, sizeof(m_androidKeyPath));
        if (!m_androidKeyPath[0] && ImGui::Button("Make a release key...")) {
            std::string path = fs::absolute("AndroidReleaseKey.pem").string();
            Android::RsaKey key; Android::Bytes cert; std::string err;
            if (Files::Exists(path)) BE::Log::Warn("%s already exists - using it", path.c_str());
            else if (!LoadOrMakeKey(path, true, s.companyName, s.companyName, key, cert, err)) BE::Log::Error("%s", err.c_str());
            std::snprintf(m_androidKeyPath, sizeof(m_androidKeyPath), "%s", path.c_str());
        }
        ImGui::TextDisabled("Every update of a published game must be signed with the same key: keep the file safe and private "
                            "(a backup!). For Google Play it's your upload key.");
    }
    if (ProjectSettings::Get().UsesLauncher())
        ImGui::TextDisabled("The launcher (encryption, sandbox, PC lock, Steam) is for PC games - this Android build has none. "
                            "Quality: Project Settings > Quality > Default Points.");
    ImGui::TextDisabled("Needs Android 11+ with Vulkan. Videos play with the phone's own decoders (H.264 MP4 plays on every phone).");
    ImGui::PopTextWrapPos();
    DrawAndroidLicense(app);
}

void BuildWindow::DrawAndroidLicense(EditorApp& app)
{
    if (m_licenseOpen && !ImGui::IsPopupOpen("Android SDK License")) ImGui::OpenPopup("Android SDK License");
    ImGui::SetNextWindowSize(ImVec2(720, 560), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Android SDK License", nullptr)) return;
    ImGui::TextWrapped(m_licenseFor == 0
        ? "Before Google's Android tools are downloaded, please read their license. They're downloaded only if you accept it."
        : "Building for Android uses Google's Android tools. Please read their license - the build goes on only if you accept it.");
    ImGui::BeginChild("##licenseText", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 3), ImGuiChildFlags_Borders);
    for (const Android::SdkLicense& l : m_licenseShown) {
        ImGui::SeparatorText(l.id.c_str());
        ImGui::TextWrapped("%s", l.text.c_str());
    }
    ImGui::EndChild();
    ImGui::Checkbox("I have read and agree to the terms and conditions above", &m_licenseTicked);
    ImGui::BeginDisabled(!m_licenseTicked);
    if (ImGui::Button(m_licenseFor == 0 ? "Accept and download" : "Accept and build", ImVec2(200, 0))) {
        std::string err;
        if (!Android::RecordAcceptance(m_licenseShown, err)) BE::Log::Error("%s", err.c_str());
        m_licenseOpen = false;
        ImGui::CloseCurrentPopup();
        if (m_licenseFor == 0 && m_sdk) m_sdk->Install();
        else if (m_licenseFor == 1) StartAndroid(app);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(120, 0))) {
        m_licenseOpen = false;
        if (m_licenseFor == 0 && m_sdk) m_sdk = std::make_unique<Android::SdkSetup>();   // back to "Set up Android..."
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void BuildWindow::StartAndroid(EditorApp& app)
{
    if (m_running) return;
    std::string ndk = Android::NdkDirectory();
    if (ndk.empty()) { Log("FAILED: set up Android first (Set up Android... above)"); m_done = true; m_ok = false; return; }
    // The license every time this user hasn't accepted it on this computer - nothing is compiled before that
    std::vector<Android::SdkLicense> lic = Android::InstalledLicenses();
    if (!Android::AllAccepted(lic)) { m_licenseShown = lic; m_licenseFor = 1; m_licenseTicked = false; m_licenseOpen = true; return; }

    if (m_thread.joinable()) m_thread.join();
    { std::lock_guard<std::mutex> g(m_lock); m_log.clear(); }
    m_done = m_ok = false;
    m_exe.clear();
    m_apk.clear();
    m_builtOther = true;                                  // not run here: installed on a phone
    if (app.sceneDirty) app.SaveScene();

    const ProjectSettings& s = ProjectSettings::Get();
    Android::ManifestInfo manifest;
    manifest.package = s.AndroidPackage();
    manifest.label = s.productName;
    manifest.versionCode = s.androidVersionCode;
    manifest.versionName = s.androidVersionName.empty() ? "1.0" : s.androidVersionName;
    manifest.orientation = s.androidOrientation == 1 ? 7 : s.androidOrientation == 2 ? 4 : 6;
    manifest.vr = s.includeVR;                            // a VR game: opens in VR on Quest / OpenXR headsets
    manifest.minSdk = 30;
    manifest.debuggable = m_androidKey == 0;
    std::string problem;
    if (!Android::ValidPackageName(manifest.package, problem)) {
        Log("FAILED: the app id '" + manifest.package + "' isn't valid: " + problem + " (Project Settings > Android > Package Name)");
        m_done = true; m_ok = false; return;
    }
    const std::string out = fs::absolute(m_out).lexically_normal().string(), name = GameFileName();
    const int abiIndex = m_androidAbi;
    const std::string keyPath = m_androidKey == 0 ? DebugKeyPath() : std::string(m_androidKeyPath);
    const bool debugKey = m_androidKey == 0;
    const std::string engine = Project::EngineDirectory();
    const std::string make = MakeProgram(engine);
    const std::string extraFlags = s.extraFlags;
    m_apkPackage = manifest.package;

    m_running = true;
    m_step = 1;
    m_thread = std::thread([this, out, name, abiIndex, keyPath, debugKey, engine, make, manifest, ndk, extraFlags]() {
        auto t0 = std::chrono::steady_clock::now();
        auto fail = [this](const std::string& why) { Log("FAILED: " + why); m_ok = false; m_done = true; m_running = false; };
        std::error_code ec;
        std::string err, output;
        auto run = [&](const std::string& cmd) -> bool {
            Log("$ " + cmd);
            int code = Platform::RunCommand(cmd, output);
            size_t shown = 0;
            for (size_t p = 0; p < output.size() && shown < 40;) {
                size_t e = output.find('\n', p);
                std::string line = output.substr(p, e == std::string::npos ? std::string::npos : e - p);
                if (code != 0 || line.find("warning") != std::string::npos || line.find("error") != std::string::npos) { Log(line); ++shown; }
                if (e == std::string::npos) break;
                p = e + 1;
            }
            return code == 0;
        };
        if (make.empty()) return fail("make isn't installed (Linux: sudo apt install make)");
        const std::string abi = kAbis[abiIndex], triple = kTriples[abiIndex];
        const std::string ndkShort = Platform::ShortPath(ndk), engineShort = Platform::ShortPath(engine);
        const std::string clang = NdkClang(ndkShort);
        if (!fs::exists(NdkClang(ndk), ec)) return fail("the NDK has no compiler at " + NdkClang(ndk) + " - set up Android again");
        unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
        Log("Target: Android " + abi + "  (" + manifest.package + ")");

        // ---- 1. the engine and its shader compiler for Android (compiled the first time; after that make only
        //         redoes what changed, e.g. after an engine update) ----
        const std::string libDir = engine + "/build/android/" + abi;
        const bool haveSource = HaveEngineSource(engine);
        if (!haveSource && (!fs::exists(libDir + "/libBrickEngine.so", ec) || (manifest.vr && !fs::exists(libDir + "/libopenxr_loader.so", ec))))
            return fail("this is the editor-only download: it has no engine source, so it can't compile the engine for Android. Build the "
                        "Android game with the full engine folder - or copy that folder's build/android/" + abi + " to " + libDir + " and build again.");
        if (!fs::exists(libDir + "/libBrickEngine.so", ec) || !fs::exists(libDir + "/libbrick_glslang.so", ec))
            Log("First Android build for " + abi + ": compiling the engine and the shader compiler for Android - this takes a few minutes...");
        if (haveSource && !run(Platform::QuoteArg(make) + " -C " + Platform::QuoteArg(engineShort) + " -f Tools/Android.mk " +
                 Platform::QuoteArg("NDK=" + ndkShort) + " ABI=" + abi + " CONFIG=Release -j" + std::to_string(jobs)))
            return fail("building the engine for Android failed (see above)");
        for (const char* f : { "libBrickEngine.so", "libc++_shared.so", "libbrick_glslang.so" })
            if (!fs::exists(libDir + "/" + f, ec)) return fail("no " + libDir + "/" + f + " after building the engine for Android");
        if (manifest.vr) {                                // VR: Khronos' OpenXR loader, from ThirdParty/openxr/src (first time only)
            if (!fs::exists(libDir + "/libopenxr_loader.so", ec)) Log("VR: compiling the OpenXR loader for Android...");
            if (haveSource && !run(Platform::QuoteArg(make) + " -C " + Platform::QuoteArg(engineShort) + " -f Tools/Android.mk " +
                     Platform::QuoteArg("NDK=" + ndkShort) + " ABI=" + abi + " CONFIG=Release openxr -j" + std::to_string(jobs)))
                return fail("building the OpenXR loader for Android failed (see above)");
        }

        // ---- 2. the project's code ----
        const std::string buildDir = "tmp/GameBuildAndroid/" + abi;
        std::string cmd = Platform::QuoteArg(make) + " -f " + Platform::QuoteArg(engineShort + "/Tools/Project.mk") + " " +
                          Platform::QuoteArg("ENGINE_DIR=" + engineShort) + " TARGET=android CONFIG=Release " +
                          Platform::QuoteArg("CXX=" + clang + " --target=" + triple + "30") + " " +
                          Platform::QuoteArg("ENGINE_LIBDIR=" + Platform::ShortPath(libDir)) + " BUILD=" + buildDir + " OBJ=" + buildDir + "/obj" +
                          " -j" + std::to_string(jobs);
        if (!extraFlags.empty()) cmd += " " + Platform::QuoteArg("EXTRA_FLAGS=" + extraFlags);
        if (!run(cmd)) return fail("the game code didn't compile for Android (see above)");
        if (!fs::exists(buildDir + "/libPlugins.so", ec)) return fail("no " + buildDir + "/libPlugins.so after compiling");
        Log("Game code compiled for Android.");

        // ---- 3. the game's archive ----
        m_step = 2;
        unsigned long long dataBytes = 0;
        auto files = CollectFiles(dataBytes);
        std::string pak = buildDir + "/game.brickpak";
        if (!Files::WriteArchive(pak, files, err)) return fail(err);
        Log("Packed " + std::to_string(files.size()) + " files (" + Size(dataBytes) + ") into the game's archive");

        // ---- 4. the APK ----
        m_step = 3;
        Android::RsaKey key; Android::Bytes cert;
        if (!LoadOrMakeKey(keyPath, debugKey, "Android Debug", "Brick Engine", key, cert, err)) return fail(err);
        Android::ApkWriter apk;
        apk.Add("AndroidManifest.xml", Android::MakeManifest(manifest));
        auto addFile = [&](const std::string& from, const std::string& to, uint32_t align) -> bool {
            std::string data;
            if (!Files::ReadAll(from, data, (size_t)2 << 30)) { err = "can't read " + from; return false; }
            apk.Add(to, data, align);
            return true;
        };
        // native libraries: 16 KB aligned and uncompressed, so Android maps them straight from the APK
        for (const char* f : { "libBrickEngine.so", "libc++_shared.so", "libbrick_glslang.so" })
            if (!addFile(libDir + "/" + f, "lib/" + abi + "/" + f, 16384)) return fail(err);
        if (!addFile(buildDir + "/libPlugins.so", "lib/" + abi + "/libPlugins.so", 16384)) return fail(err);
        if (manifest.vr && !addFile(libDir + "/libopenxr_loader.so", "lib/" + abi + "/libopenxr_loader.so", 16384)) return fail(err);
        if (fs::exists(buildDir + "/libGameScripts.so", ec) && !addFile(buildDir + "/libGameScripts.so", "lib/" + abi + "/libGameScripts.so", 16384))
            return fail(err);
        if (!addFile(pak, "assets/game.brickpak", 16384)) return fail(err);
        {   // the credits this game must carry (as LICENSES.txt next to desktop games)
            auto file = [&](const std::string& rel) { std::string text; Files::ReadAll(engine + "/" + rel, text); return text; };
            std::string bar(78, '='), lic = name + " - licenses of the software inside this game\n\n"
                "This game was made with Brick Engine. The game itself belongs to its creator; the texts below are the\n"
                "licenses of the engine and of the libraries built into this game, which ask to be included with it.\n";
            auto section = [&](const std::string& title, const std::string& text) { lic += "\n" + bar + "\n" + title + "\n" + bar + "\n\n" + text + "\n"; };
            section("Brick Engine", file("LICENSE"));
            section("Dear ImGui - https://github.com/ocornut/imgui", file("ThirdParty/imgui/LICENSE.txt"));
            section("ImGuizmo - https://github.com/CedricGuillemet/ImGuizmo", file("ThirdParty/ImGuizmo/LICENSE"));
            section("GLM (used under the MIT License) - https://github.com/g-truc/glm", file("ThirdParty/glm/copying.txt"));
            section("JSON for Modern C++ (nlohmann/json) - https://github.com/nlohmann/json", file("ThirdParty/nlohmann/LICENSE.MIT"));
            section("Lua 5.4 - https://www.lua.org", file("ThirdParty/lua/LICENSE.txt"));
            section("glslang - https://github.com/KhronosGroup/glslang", file("ThirdParty/glslang/LICENSE.txt"));
            section("Vulkan-Headers - https://github.com/KhronosGroup/Vulkan-Headers", file("ThirdParty/vulkan/LICENSE.txt"));
            section("Android native_app_glue (Android Open Source Project)",
                    "Copyright (C) 2010 The Android Open Source Project. Licensed under the Apache License, Version 2.0\n"
                    "(the same text as the Vulkan-Headers section above; https://www.apache.org/licenses/LICENSE-2.0).");
            section("LLVM libc++ (libc++_shared.so)", "Apache License v2.0 with LLVM Exceptions - https://llvm.org/LICENSE.txt");
            if (manifest.vr) {
                section("OpenXR loader - https://github.com/KhronosGroup/OpenXR-SDK", file("ThirdParty/openxr/LICENSE"));
                section("JsonCpp (inside the OpenXR loader) - https://github.com/open-source-parsers/jsoncpp", file("ThirdParty/openxr/src/external/jsoncpp/LICENSE"));
                section("jnipp (inside the OpenXR loader) - https://github.com/mitchdowd/jnipp", file("ThirdParty/openxr/src/external/jnipp/LICENSE"));
            }
            apk.Add("assets/LICENSES.txt", lic);
        }
        fs::create_directories(out, ec);
        std::string apkPath = (fs::path(out) / (name + "-" + abi + ".apk")).string();
        if (!apk.WriteSigned(apkPath, key, cert, err)) return fail(err);
        Log("APK: " + fs::path(apkPath).filename().string() + " (" + Size(fs::file_size(apkPath, ec)) + "), signed with the " +
            (debugKey ? "debug key (for testing; Google Play needs a release key)" : "release key " + keyPath));

        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        char done[128];
        std::snprintf(done, sizeof(done), "Built in %.1f s.", secs);
        Log(done);
        m_apk = apkPath;
        m_step = 4;
        m_ok = true;
        m_done = true;
        m_running = false;
    });
}

void BuildWindow::InstallOnPhone()
{
    if (m_running || m_apk.empty()) return;
    std::string adb = Android::AdbPath();
    if (adb.empty()) { Log("adb isn't there - set up Android again to get it (platform-tools)"); return; }
    if (m_thread.joinable()) m_thread.join();
    m_running = true;
    std::string apk = m_apk, package = m_apkPackage;
    m_thread = std::thread([this, adb, apk, package]() {
        std::string out;
        Log("Installing on the phone (USB debugging must be on, and the phone may ask you to allow this computer)...");
        int code = Platform::RunCommand(Platform::QuoteArg(adb) + " install -r " + Platform::QuoteArg(apk), out);
        Log(out);
        if (code == 0) {
            Platform::RunCommand(Platform::QuoteArg(adb) + " shell am start -n " + Platform::QuoteArg(package + "/android.app.NativeActivity"), out);
            Log("Started on the phone. Its log: adb logcat -s BrickEngine");
        } else Log("FAILED: couldn't install it on the phone (see above)");
        m_running = false;
    });
}

} // namespace BE
