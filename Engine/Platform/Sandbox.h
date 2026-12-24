// =============================================================================
//  Sandbox.h  -  a built game sandboxing itself (Build window > Protection > Sandboxing, or a file named
//  Sandbox.on next to the game / its launcher).
//
//  The sandboxed game can read and run the system's files and its own folder, write only to its save
//  folder (saves, logs, Settings.json, caches), and use the network (multiplayer). Its code - the game's
//  own C++ and Lua, a mod's, or anything it downloads - can't change the rest of the computer.
//
//    Linux:   Landlock (kernel 5.13+): the game restricts itself as it starts, before any game code is loaded.
//    Windows: AppContainer: a program can't put itself in one, so the game starts itself again inside one
//             and waits for it (Enter returns that run's exit code through relaunchExit).
//  Not possible on this computer: Enter says why, and the game runs normally with a warning.
// =============================================================================
#pragma once
#include <string>

namespace BE {
namespace Sandbox {

// Does this game want a sandbox? (its build setting, or Sandbox.on next to the game or its launcher)
bool Wanted(bool buildSetting, const std::string& exePath);

// gameDir: the folder the game's files are in (read only); saveDir: its save folder (read + write).
// vr: a game built with Include VR Libraries - the one exception (without them: the strict sandbox): Linux also allows the VR runtime's files (Monado, WiVRn and
// its flatpak, SteamVR, runtimes Steam's container imports); Windows runs VR without the sandbox (headset
// software can't work inside an AppContainer) and says so.
// Returns true when the sandbox is on. On Windows the first call starts the sandboxed copy: then
// relaunched = true and relaunchExit holds its exit code - the caller just returns it.
bool Enter(const std::string& gameDir, const std::string& saveDir, bool vr, int argc, char** argv,
           bool& relaunched, int& relaunchExit, std::string& why);

} // namespace Sandbox
} // namespace BE
