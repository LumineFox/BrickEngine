// =============================================================================
//  GameModule.h  -  Compiles the project's C++ and hot-loads it.
//
//      Plugins/**/*.cpp  ->  tmp/Build/Plugins.<so|dll>
//      Assets/**/*.cpp   ->  tmp/Build/GameScripts.<so|dll>
//
//  The build runs:  make -f <engine>/Tools/Project.mk  (GCC), in the
//  background.  Errors go to the Console.  On success the scene is kept and
//  the new code is swapped in - the same feel as Unity's script reload.
// =============================================================================
#pragma once
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <filesystem>

namespace BE {

class GameModule {
public:
    ~GameModule();

    std::string PluginsLibrary() const;   // tmp/Build/Plugins.so
    std::string ScriptsLibrary() const;   // tmp/Build/GameScripts.so

    bool Load();                 // loads fresh copies of both libraries (Plugins first)
    // A built game: Code/Plugins + Code/GameScripts from the mounted game archive, loaded from memory
    bool LoadFromArchive();
    // The make command line for the project code (settings checked; empty + error if they're unsafe).
    // extraVars: more make variables, e.g. "CONFIG=Release BUILD=tmp/GameBuild".
    // compiler: use this one instead of Project Settings' (cross-compiling: the MinGW g++).
    static std::string MakeCommand(const std::string& extraVars, std::string& error, const std::string& compiler = "");
    void Unload();    // every component from them must be destroyed first!
    bool IsLoaded() const { return m_plugins != nullptr; }

    void StartBuild();
    bool IsBuilding() const { return m_building; }
    bool PollFinished(bool& success, std::string& output);   // true once, when a build ends

    bool SourcesChanged();          // Plugins/ or Assets/ code changed since the last call
    bool BuildIsStale() const;      // libraries missing or older than a source file

private:
    void* m_plugins = nullptr;
    void* m_scripts = nullptr;
    int   m_loadCounter = 0;
    std::string m_cacheDir;

    std::thread       m_thread;
    std::atomic<bool> m_building { false };
    std::atomic<bool> m_finished { false };
    bool              m_success = false;
    std::string       m_output;
    std::mutex        m_mutex;

    std::filesystem::file_time_type m_lastSeenTime {};
    size_t m_lastSeenCount = 0;
    bool   m_scannedOnce = false;
};

} // namespace BE
