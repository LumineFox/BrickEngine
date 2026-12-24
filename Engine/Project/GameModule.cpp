#include "Project/GameModule.h"
#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include "Scene/ComponentRegistry.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "Core/Files.h"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace fs = std::filesystem;

namespace BE {

static bool IsCodeFile(const fs::path& p)
{
    auto ext = p.extension().string();
    return ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".cc";
}

// Newest code file + how many there are, in Plugins/ and Assets/
static void ScanSources(fs::file_time_type& newest, size_t& count, bool& anyScriptCpp)
{
    std::error_code ec;
    newest = fs::file_time_type::min();   // NOT {} - with GCC that means the year 2174
    count = 0;
    anyScriptCpp = false;
    for (const char* root : { "Plugins", "Assets" }) {
        if (!fs::exists(root, ec)) continue;
        for (auto& e : fs::recursive_directory_iterator(root, ec)) {
            if (!e.is_regular_file(ec) || !IsCodeFile(e.path())) continue;
            ++count;
            if (std::string(root) == "Assets" && e.path().extension() == ".cpp") anyScriptCpp = true;
            auto t = e.last_write_time(ec);
            if (t > newest) newest = t;
        }
    }
}

GameModule::~GameModule()
{
    if (m_thread.joinable()) m_thread.join();
    // Libraries stay loaded until the process exits (components may still exist).
}

std::string GameModule::PluginsLibrary() const { return std::string("tmp/Build/Plugins") + Platform::SharedLibraryExtension(); }
std::string GameModule::ScriptsLibrary() const { return std::string("tmp/Build/GameScripts") + Platform::SharedLibraryExtension(); }

bool GameModule::Load()
{
    if (IsLoaded()) Unload();
    std::error_code ec;
    if (!fs::exists(PluginsLibrary(), ec)) { Log::Warn("Plugins are not compiled yet."); return false; }

    // Load COPIES in a fresh folder each time: Windows can't overwrite a DLL that
    // is in use, and Linux would hand back the cached old library for the same path.
    // Both files keep their real names so GameScripts finds "Plugins" next to it.
    fs::create_directories("tmp/Cache", ec);
    for (auto& old : fs::directory_iterator("tmp/Cache", ec)) fs::remove_all(old.path(), ec);   // locked ones stay; fine
    m_cacheDir = "tmp/Cache/" + std::to_string(++m_loadCounter);
    fs::create_directories(m_cacheDir, ec);

    std::string ext = Platform::SharedLibraryExtension();
    std::string pluginsCopy = m_cacheDir + "/Plugins" + ext;
    std::string scriptsCopy = m_cacheDir + "/GameScripts" + ext;
    std::string error;
    if (!Files::Copy(PluginsLibrary(), pluginsCopy, error)) { Log::Error("Could not copy Plugins library: %s", error.c_str()); return false; }

    ComponentRegistry::SetLoadingModule("Plugins");
    m_plugins = Platform::OpenLibrary(fs::absolute(pluginsCopy).string(), error, /*global*/ true);
    ComponentRegistry::SetLoadingModule("");
    if (!m_plugins) { Log::Error("Could not load Plugins: %s", error.c_str()); return false; }

    fs::file_time_type newest; size_t count; bool anyScripts;
    ScanSources(newest, count, anyScripts);
    if (anyScripts && fs::exists(ScriptsLibrary(), ec)) {
        if (!Files::Copy(ScriptsLibrary(), scriptsCopy, error)) Log::Error("Could not copy GameScripts library: %s", error.c_str());
        ComponentRegistry::SetLoadingModule("Scripts");
        m_scripts = Platform::OpenLibrary(fs::absolute(scriptsCopy).string(), error, false);
        ComponentRegistry::SetLoadingModule("");
        if (!m_scripts) Log::Error("Could not load GameScripts: %s", error.c_str());
    }

    int plugins = 0, scripts = 0;
    for (auto* info : ComponentRegistry::All()) {
        if (info->module == "Plugins") ++plugins;
        if (info->module == "Scripts") ++scripts;
    }
    Log::Info("Loaded %d plugin component%s and %d script component%s",
              plugins, plugins == 1 ? "" : "s", scripts, scripts == 1 ? "" : "s");
    return true;
}

bool GameModule::LoadFromArchive()
{
    if (IsLoaded()) Unload();
#if defined(__ANDROID__)
    // Android loads code only from the APK's lib/<abi>/ folder (where the Build window puts it), by file name
    {
        std::string error;
        ComponentRegistry::SetLoadingModule("Plugins");
        m_plugins = Platform::OpenLibrary("libPlugins.so", error, /*global*/ true);
        ComponentRegistry::SetLoadingModule("");
        if (!m_plugins) { Log::Error("Could not load the game's Plugins: %s", error.c_str()); return false; }
        ComponentRegistry::SetLoadingModule("Scripts");
        m_scripts = Platform::OpenLibrary("libGameScripts.so", error, false);
        ComponentRegistry::SetLoadingModule("");
        return true;                                   // no GameScripts: a game without C++ scripts
    }
#endif
    std::string ext = Platform::SharedLibraryExtension(), bytes, error;
    if (!Files::ReadAll("Code/Plugins" + ext, bytes, (size_t)1 << 30)) { Log::Error("The game archive has no Code/Plugins%s", ext.c_str()); return false; }
    ComponentRegistry::SetLoadingModule("Plugins");
    m_plugins = Platform::OpenLibraryFromMemory("Plugins" + ext, bytes, error, /*global*/ true);
    ComponentRegistry::SetLoadingModule("");
    if (!m_plugins) { Log::Error("Could not load the game's Plugins: %s", error.c_str()); return false; }
    if (Files::ReadAll("Code/GameScripts" + ext, bytes, (size_t)1 << 30)) {
        ComponentRegistry::SetLoadingModule("Scripts");
        m_scripts = Platform::OpenLibraryFromMemory("GameScripts" + ext, bytes, error, false);
        ComponentRegistry::SetLoadingModule("");
        if (!m_scripts) Log::Error("Could not load the game's scripts: %s", error.c_str());
    }
    return true;
}

void GameModule::Unload()
{
    // Scripts first: they depend on Plugins.
    if (m_scripts) { Platform::CloseLibrary(m_scripts); m_scripts = nullptr; }
    if (m_plugins) { Platform::CloseLibrary(m_plugins); m_plugins = nullptr; }
}

// Project settings end up in a command line (and make hands them to a shell again), so they may only
// hold what a program name / compiler flag needs - no ; & | $ ` " ' < > ( ) and the like.
static bool PlainCommandText(const std::string& text, bool allowSpaces, std::string& bad)
{
    for (char c : text) {
        bool ok = std::isalnum((unsigned char)c) || std::strchr("_-+=.,/:@", c) != nullptr ||
                  (c == '\\' && Platform::Name()[0] == 'W') || (c == ' ' && allowSpaces);
        if (!ok) { bad = std::string(1, c); return false; }
    }
    return true;
}

std::string GameModule::MakeCommand(const std::string& extraVars, std::string& error, const std::string& compilerOverride)
{
    const ProjectSettings& s = ProjectSettings::Get();
    const std::string compiler = compilerOverride.empty() ? s.compiler : compilerOverride;
    std::string bad;
    if (!PlainCommandText(s.EffectiveMakeCommand(), false, bad) || !PlainCommandText(compiler, false, bad)) {
        error = "Project Settings > Scripting: the Compiler / Make Command can't contain '" + bad + "' - only a program name or path.";
        return std::string();
    }
    if (!PlainCommandText(s.extraFlags, true, bad)) {
        error = "Project Settings > Scripting: Extra Flags can't contain '" + bad + "' - only compiler flags like -Wall -O2 -DNAME=1.";
        return std::string();
    }
    unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
    std::string engine = Project::EngineDirectory();
    {   // an editor copied out of its engine folder: say what's missing instead of make's "No such file"
        std::error_code ec;
        if (!fs::exists(engine + "/Tools/Project.mk", ec) || !fs::exists(engine + "/Engine", ec)) {
            error = "Can't compile the project's C++: the engine files (Engine/, Tools/, ThirdParty/) aren't with the editor in "
                    + engine + ". Keep the editor in the folder it came in, with everything around it - "
                    "the editor on its own can open projects but not compile their code.";
            return std::string();
        }
    }

    // Windows: the engine's own compiler (ThirdParty/toolchain/windows-x64 - GCC for Windows with make and a small
    // shell) - nothing to install. A Make Command set in Project Settings means your own make (e.g. MSYS2's) instead.
#ifdef _WIN32
    const bool windows = true;
    if (s.makeCommand.empty()) {
        std::error_code ec;
        std::string tc = engine + "/ThirdParty/toolchain/windows-x64";
        if (fs::exists(tc + "/bin/mingw32-make.exe", ec) && fs::exists(tc + "/bin/g++.exe", ec)) {
            Platform::PrependToPath(tc + "/bin");          // g++, as, ld and sh are found there (also by make)
            std::string implib = fs::path(Platform::ExecutableDirectory() + "/libBrickEditor.a").generic_string();
            std::string cmd = Platform::QuoteArg(tc + "/bin/mingw32-make.exe")
                            + " -f " + Platform::QuoteArg(fs::path(engine + "/Tools/Project.mk").generic_string())
                            + " " + Platform::QuoteArg("ENGINE_DIR=" + fs::path(engine).generic_string()) + " TARGET=windows"
                            + " " + Platform::QuoteArg("CXX=" + compiler)          // "g++": the toolchain's, from PATH
                            + " " + Platform::QuoteArg("ENGINE_IMPLIB=" + implib)
                            + " -j" + std::to_string(jobs);
            if (!s.extraFlags.empty()) cmd += " " + Platform::QuoteArg("EXTRA_FLAGS=" + s.extraFlags);
            return cmd + " " + extraVars;
        }
    }
#else
    const bool windows = false;
#endif

    // the make program by its full path: cmd.exe would otherwise run a "mingw32-make" from the project folder
    std::string make = Platform::FindProgram(s.EffectiveMakeCommand());
    if (make.empty() && windows) {
        error = "The engine's Windows compiler is missing (ThirdParty/toolchain/windows-x64 - it comes with the Windows "
                "download, or make it with ThirdParty/toolchain/get_windows_toolchain.sh). Or set Project Settings > "
                "Scripting > Make Command to your own MinGW make.";
        return std::string();
    }
    if (make.empty()) {
        error = "Couldn't find '" + s.EffectiveMakeCommand() + "' - install make (Linux) / MSYS2 mingw32-make (Windows), "
                "or set Project Settings > Scripting > Make Command.";
        return std::string();
    }
    std::string cmd = Platform::QuoteArg(make)
                    + " -f " + Platform::QuoteArg(engine + "/Tools/Project.mk")
                    + " " + Platform::QuoteArg("ENGINE_DIR=" + engine)
                    + " " + Platform::QuoteArg("CXX=" + compiler)
                    + " -j" + std::to_string(jobs);
    if (windows)   // plugins call the engine inside the running BrickEditor.exe: its import library sits next to it
        cmd += " " + Platform::QuoteArg("ENGINE_IMPLIB=" + fs::path(Platform::ExecutableDirectory() + "/libBrickEditor.a").generic_string());
    if (!s.extraFlags.empty()) cmd += " " + Platform::QuoteArg("EXTRA_FLAGS=" + s.extraFlags);
    return cmd + " " + extraVars;
}

void GameModule::StartBuild()
{
    if (m_building) return;
    if (m_thread.joinable()) m_thread.join();

    const ProjectSettings& s = ProjectSettings::Get();
    std::string why;
    std::string cmd = MakeCommand(std::string("CONFIG=") + (s.scriptConfig == BuildConfig::Release ? "Release" : "Debug"), why);
    if (cmd.empty()) {
        Log::Error("%s", why.c_str());
        std::lock_guard<std::mutex> lock(m_mutex);
        m_output = why;
        m_success = false;
        m_finished = true;
        return;
    }

    Log::Info("Compiling Plugins + scripts...");
    m_building = true;
    m_finished = false;
    m_thread = std::thread([this, cmd]() {
        std::string out;
        int code = Platform::RunCommand(cmd, out);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_output = "$ " + cmd + "\n" + out;
        m_success = (code == 0);
        m_finished = true;
        m_building = false;
    });
}

bool GameModule::PollFinished(bool& success, std::string& output)
{
    if (!m_finished) return false;
    if (m_thread.joinable()) m_thread.join();
    std::lock_guard<std::mutex> lock(m_mutex);
    m_finished = false;
    success = m_success;
    output = m_output;
    return true;
}

bool GameModule::SourcesChanged()
{
    fs::file_time_type newest; size_t count; bool anyScripts;
    ScanSources(newest, count, anyScripts);
    bool changed = m_scannedOnce && (newest != m_lastSeenTime || count != m_lastSeenCount);
    m_lastSeenTime = newest;
    m_lastSeenCount = count;
    m_scannedOnce = true;
    return changed;
}

// The newest engine header: project code must be rebuilt after an engine update, because
// Plugins and scripts are compiled against these headers.
static fs::file_time_type NewestEngineHeader()
{
    std::error_code ec;
    fs::file_time_type newest = fs::file_time_type::min();
    fs::path dir = fs::path(Project::EngineDirectory()) / "Engine";
    if (!fs::exists(dir, ec)) return newest;
    for (auto& e : fs::recursive_directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".h") continue;
        auto t = e.last_write_time(ec);
        if (!ec && t > newest) newest = t;
    }
    return newest;
}

bool GameModule::BuildIsStale() const
{
    std::error_code ec;
    if (!fs::exists(PluginsLibrary(), ec)) return true;
    fs::file_time_type newest; size_t count; bool anyScripts;
    ScanSources(newest, count, anyScripts);
    newest = std::max(newest, NewestEngineHeader());
    auto libTime = fs::last_write_time(PluginsLibrary(), ec);
    if (anyScripts) {
        if (!fs::exists(ScriptsLibrary(), ec)) return true;
        libTime = std::min(libTime, fs::last_write_time(ScriptsLibrary(), ec));
    }
    return newest > libTime;
}

} // namespace BE
