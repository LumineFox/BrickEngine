// =============================================================================
//  Launcher.cpp  -  the small program players start for a game built with a launcher
//  (Build window > Protection > Launcher). It has no window of its own. Before the game starts it:
//
//    1. Quality: on the first start (no Settings.json in the save folder yet) it looks at the hardware
//       (Engine/Platform/Hardware.h), works out its quality points (-2 .. 10) and writes Settings.json.
//    2. PC lock (optional): remembers this PC the first time; on another PC it refuses to start.
//    3. Steam (optional): checks through the Steam API that the player owns the game.
//       A failed check can delete the game's data pack (optional: "Delete files if checks fail").
//    4. Starts the game (<Game>_Data/<Game>) with its key: built into this launcher, or (launcher without
//       a built-in key) from <Game>.brickkey next to it, or passed on: --key <hex> / --key-file <file>.
//       Its own arguments are passed on too (e.g. --renderer=vulkan).
//
//  `make` builds it once (build/BrickLauncher, build/windows/BrickLauncher.exe). For each game the Build
//  window copies it and writes the game's details into kSlot below - so making a game needs no compiler for
//  the launcher, on any OS. It uses no engine code at run time and no DLLs next to it (linked statically);
//  the Steam API library is only loaded when the game was built for Steam.
//  Sandboxing isn't done here: the game sandboxes itself as it starts (Engine/Platform/Sandbox.h), so games
//  without a launcher can have it too.
// =============================================================================
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include "Platform/Hardware.h"
#include "Project/QualityLevels.h"
#if defined(_WIN32)
  #include <windows.h>
  #include <shellapi.h>
#else
  #include <climits>
  #include <unistd.h>
  #include <fcntl.h>
  #include <dlfcn.h>
  #include <sys/stat.h>
  #include <sys/wait.h>
#endif

// Filled in by the Build window in each game's copy (512 bytes):
//   0 marker (32, how the Build window finds the slot) | 32 mask (32) | 64 key XOR mask (32; all zero = no key built in)
//   96 flags (4) | 100 Steam App ID (4) | 104 game path (160, '/', ends with 0) | 264 save folder name (96) | 360 reserved
// The key is only masked, not hidden: this stops casual reading of the file, nothing more.
static volatile const unsigned char kSlot[512] = "BRICK-LAUNCHER-SLOT-v2-8d41f6b3";
enum Flags : uint32_t { KeyBuiltIn = 1, Sandbox = 2 /* the game does it */, PcLock = 4, DeleteOnFail = 8, Steam = 16 };

static uint32_t U32(int at) { return (uint32_t)kSlot[at] | ((uint32_t)kSlot[at + 1] << 8) | ((uint32_t)kSlot[at + 2] << 16) | ((uint32_t)kSlot[at + 3] << 24); }
static uint32_t SlotFlags() { return U32(96); }
static uint32_t SteamAppId() { return U32(100); }
static std::string SlotText(int at, int size) { std::string s; for (int i = 0; i < size - 1 && kSlot[at + i]; ++i) s += (char)kSlot[at + i]; return s; }
static std::string GamePath() { return SlotText(104, 160); }
static std::string SaveName() { return SlotText(264, 96); }

static std::string KeyHex()
{
    static const char digits[] = "0123456789abcdef";
    std::string hex;
    for (int i = 0; i < 32; ++i) {
        unsigned char k = (unsigned char)(kSlot[64 + i] ^ kSlot[32 + i]);
        hex += digits[k >> 4];
        hex += digits[k & 15];
    }
    return hex;
}

// ---- SHA-256 (for the PC lock) ----
static std::string Sha256Hex(const std::string& msg)
{
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
        0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
        0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
        0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    std::string m = msg;
    uint64_t bits = (uint64_t)msg.size() * 8;
    m += (char)0x80;
    while (m.size() % 64 != 56) m += (char)0;
    for (int i = 7; i >= 0; --i) m += (char)((bits >> (i * 8)) & 0xff);
    auto rot = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = ((uint32_t)(unsigned char)m[off + i * 4] << 24) | ((uint32_t)(unsigned char)m[off + i * 4 + 1] << 16) |
                   ((uint32_t)(unsigned char)m[off + i * 4 + 2] << 8) | (uint32_t)(unsigned char)m[off + i * 4 + 3];
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t t1 = hh + (rot(e, 6) ^ rot(e, 11) ^ rot(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            uint32_t t2 = (rot(a, 2) ^ rot(a, 13) ^ rot(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    char out[65];
    for (int i = 0; i < 8; ++i) std::snprintf(out + i * 8, 9, "%08x", h[i]);
    return std::string(out, 64);
}

// ---- small file helpers ----
static bool ReadFile(const std::string& path, std::string& out)
{
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    out.clear();
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < (1u << 20)) out.append(buf, n);
    std::fclose(f);
    return true;
}
static bool WriteFile(const std::string& path, const std::string& text)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}
static bool Exists(const std::string& path) { FILE* f = std::fopen(path.c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
static std::string Trim(std::string s)
{
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\0')) s.pop_back();
    while (!s.empty() && (s[0] == ' ' || s[0] == '{')) s.erase(0, 1);
    while (!s.empty() && s.back() == '}') s.pop_back();
    return s;
}

// ---- OS specifics: messages, folders, the machine id ----
#if defined(_WIN32)
static std::wstring Wide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::string Narrow(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static void Message(const std::string& text, bool error = true)
{
    MessageBoxW(nullptr, Wide(text).c_str(), Wide(SaveName().empty() ? "Game launcher" : SaveName()).c_str(), MB_OK | (error ? MB_ICONERROR : MB_ICONWARNING));
}
static std::string ConfigDir()
{
    wchar_t buf[32768];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, 32768);
    return (n ? Narrow(std::wstring(buf, n)) : std::string(".")) + "\\BrickEngine";
}
static void MakeDirs(const std::string& path)
{
    std::wstring w = Wide(path);
    for (size_t i = 3; i <= w.size(); ++i) if (i == w.size() || w[i] == L'\\' || w[i] == L'/') CreateDirectoryW(w.substr(0, i).c_str(), nullptr);
}
static std::string MachineId()
{
    wchar_t buf[128];
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                     nullptr, buf, &size) == ERROR_SUCCESS) return Narrow(buf);
    return "";
}
static bool DeleteFileAt(const std::string& path) { return DeleteFileW(Wide(path).c_str()) != 0; }
#else
static void Message(const std::string& text, bool error = true)
{
    std::fprintf(stderr, "%s\n", text.c_str());
    // a window for people who started it from their desktop (whichever dialog tool the system has)
    const char* title = "Game launcher";
    for (const char* tool : { "/usr/bin/zenity", "/usr/bin/kdialog", "/usr/bin/xmessage" }) {
        if (access(tool, X_OK) != 0) continue;
        pid_t pid = fork();
        if (pid == 0) {
            std::string t = text;
            if (std::strstr(tool, "zenity")) execl(tool, tool, error ? "--error" : "--warning", "--no-markup", "--title", title, "--text", t.c_str(), (char*)nullptr);
            else if (std::strstr(tool, "kdialog")) execl(tool, tool, "--title", title, error ? "--error" : "--sorry", t.c_str(), (char*)nullptr);
            else execl(tool, tool, "-center", t.c_str(), (char*)nullptr);
            _exit(127);
        }
        if (pid > 0) { int status = 0; waitpid(pid, &status, 0); if (WIFEXITED(status) && WEXITSTATUS(status) != 127) return; }
    }
}
static std::string ConfigDir()
{
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::string(xdg) + "/BrickEngine";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.config/BrickEngine";
}
static void MakeDirs(const std::string& path)
{
    for (size_t i = 1; i <= path.size(); ++i) if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0700);
}
static std::string MachineId()
{
    std::string id;
    if (ReadFile("/etc/machine-id", id) || ReadFile("/var/lib/dbus/machine-id", id)) return Trim(id);
    return "";
}
static bool DeleteFileAt(const std::string& path) { return unlink(path.c_str()) == 0; }
#endif

static std::string g_gameDir, g_pak;   // <launcher folder>/<Game>_Data, its .brickpak

// A check failed: maybe delete the game's data pack ("Delete files if checks fail"), then say why and stop
static int Refuse(const std::string& why)
{
    std::string text = why;
    if ((SlotFlags() & DeleteOnFail) && !g_pak.empty() && Exists(g_pak)) {
        if (DeleteFileAt(g_pak)) text += "\n\nThe game's data was deleted, as its maker chose for failed checks.";
    }
    Message(text);
    return 1;
}

// ---- 1. Quality: Settings.json from this PC's hardware, the first time ----
static void MakeSettings(const std::string& saveDir)
{
    std::string path = saveDir + "/Settings.json";
    if (Exists(path)) return;
    BE::HardwareInfo h = BE::DetectHardware();
    int points = BE::HardwareScore(h);
    MakeDirs(saveDir);
    WriteFile(path, BE::QualityToJson(BE::QualityForPoints(points), BE::HardwareSummary(h)));
}

// ---- 2. PC lock: <Game>_Data/<Game>.pclock holds a fingerprint of the first PC it ran on ----
static int CheckPcLock(std::string& notice)
{
    if (!(SlotFlags() & PcLock)) return 0;
    std::string machine = MachineId();
    if (machine.empty()) { notice += "This PC has no machine id, so the game couldn't check that it belongs here. "; return 0; }
    std::string mine = Sha256Hex("BrickEngine PC lock v1|" + SaveName() + "|" + machine);
    std::string lock = g_pak.substr(0, g_pak.size() - 9) + ".pclock";     // <Game>.brickpak -> <Game>.pclock
    std::string stored;
    if (ReadFile(lock, stored)) {
        if (Trim(stored) != mine)
            return Refuse("This copy of " + SaveName() + " was set up on a different PC, so it won't start here.\n\n"
                          "If you own the game, install it again from where you got it.");
        return 0;
    }
    if (!WriteFile(lock, mine + "\n"))
        notice += "The game couldn't remember this PC (its folder is read-only). ";
    return 0;
}

// ---- 3. Steam: does the player own the game? (the Steam API from the Steamworks SDK, next to the launcher) ----
static int CheckSteam(const std::string& dir)
{
    if (!(SlotFlags() & Steam)) return 0;
    uint32_t appId = SteamAppId();
    typedef bool (*RestartFn)(uint32_t);
    typedef int  (*InitFlatFn)(char*);
    typedef bool (*InitFn)();
    typedef void* (*AppsFn)();
    typedef bool (*SubscribedFn)(void*);
    typedef void (*ShutdownFn)();
#if defined(_WIN32)
    HMODULE lib = LoadLibraryExW(Wide(dir + "steam_api64.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    auto sym = [&](const char* n) { return lib ? (void*)GetProcAddress(lib, n) : nullptr; };
    const char* libName = "steam_api64.dll";
#else
    void* lib = dlopen((dir + "libsteam_api.so").c_str(), RTLD_NOW | RTLD_LOCAL);
    auto sym = [&](const char* n) { return lib ? dlsym(lib, n) : nullptr; };
    const char* libName = "libsteam_api.so";
#endif
    if (!lib) return Refuse(std::string("This game needs Steam, but ") + libName + " is missing from its folder.");
    auto restart  = (RestartFn)sym("SteamAPI_RestartAppIfNecessary");
    auto initFlat = (InitFlatFn)sym("SteamAPI_InitFlat");
    auto init     = (InitFn)sym("SteamAPI_Init");
    auto subscribed = (SubscribedFn)sym("SteamAPI_ISteamApps_BIsSubscribed");
    auto shutdown = (ShutdownFn)sym("SteamAPI_Shutdown");
    AppsFn apps = nullptr;
    for (const char* n : { "SteamAPI_SteamApps_v008", "SteamAPI_SteamApps_v009", "SteamAPI_SteamApps_v007" })
        if (!apps) apps = (AppsFn)sym(n);
    if (!restart || (!initFlat && !init) || !apps || !subscribed)
        return Refuse(std::string(libName) + " doesn't look like the Steam API (use the one from the Steamworks SDK).");
    if (appId && restart(appId)) std::exit(0);            // not started by Steam: Steam starts it again
    char err[1024] = {};
    bool ok = initFlat ? initFlat(err) == 0 : init();
    if (!ok) return Refuse("Couldn't connect to Steam" + std::string(err[0] ? std::string(" (") + err + ")" : std::string()) +
                           ".\n\nStart Steam, log in with the account that owns " + SaveName() + ", and start the game from there.");
    void* steamApps = apps();
    bool owns = steamApps && subscribed(steamApps);
    if (shutdown) shutdown();
    if (!owns) return Refuse("The Steam account that's logged in doesn't own " + SaveName() + ".");
    return 0;
}

// ---- 4. the key: built in, a key file next to the launcher, or passed on the command line ----
// Fills keyArgs with what the game gets ("--key <hex>" / "--key-file <path>"); "" = nothing to give it.
static bool KeyArgs(const std::string& dir, const std::vector<std::string>& args, std::vector<std::string>& keyArgs)
{
    for (size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i] == "--key" || args[i] == "--key-file") return true;   // passed through as given
    if (SlotFlags() & KeyBuiltIn) { keyArgs = { "--key", KeyHex() }; return true; }
    std::string rel = GamePath();
    std::string name = rel.substr(rel.find('/') + 1);
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".exe") == 0) name.resize(name.size() - 4);
    std::string file = dir + name + ".brickkey";
    if (Exists(file)) { keyArgs = { "--key-file", file }; return true; }
    return false;
}

// Everything before starting the game. Returns 0 to go on; notice = a warning the game shows over itself.
static int Prepare(const std::string& dir, std::string& saveDir, std::string& notice)
{
    std::string rel = GamePath();
    g_gameDir = dir + rel.substr(0, rel.find('/'));
    std::string exeName = rel.substr(rel.find('/') + 1);
    std::string stem = exeName;
    if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".exe") == 0) stem.resize(stem.size() - 4);
    g_pak = g_gameDir + "/" + stem + ".brickpak";
    std::string name = SaveName();
    if (name.empty()) name = stem;
#if defined(_WIN32)
    saveDir = ConfigDir() + "\\Saves\\" + name;
#else
    saveDir = ConfigDir() + "/Saves/" + name;
#endif
    MakeDirs(saveDir);
    MakeSettings(saveDir);
    if (int r = CheckPcLock(notice)) return r;
    if (int r = CheckSteam(dir)) return r;
    return 0;
}

#if defined(_WIN32)
static std::wstring Quote(const std::wstring& s) { return L"\"" + s + L"\""; }

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    std::string rel = GamePath();
    if (rel.empty()) { Message("This launcher hasn't been set up for a game."); return 1; }

    wchar_t self[32768];
    DWORD n = GetModuleFileNameW(nullptr, self, 32768);
    std::wstring wdir(self, n);
    wdir = wdir.substr(0, wdir.find_last_of(L"\\/") + 1);
    std::string dir = Narrow(wdir);
    std::wstring game = wdir + Wide(rel);
    for (wchar_t& c : game) if (c == L'/') c = L'\\';
    std::wstring gameDir = game.substr(0, game.find_last_of(L'\\'));

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.push_back(Narrow(argv[i]));

    std::string saveDir, notice;
    if (int r = Prepare(dir, saveDir, notice)) return r;
    std::vector<std::string> keyArgs;
    if (!KeyArgs(dir, args, keyArgs))
        return Refuse("This game's files are locked and its key isn't here.\n\nPut its key file next to the launcher, or start it with "
                      "--key-file <file> (or --key <key>).");

    std::wstring cmd = Quote(game);
    for (const std::string& k : keyArgs) cmd += L" " + Quote(Wide(k));
    if (!notice.empty()) cmd += L" --launcher-notice " + Quote(Wide(notice));
    for (const std::string& a : args) cmd += L" " + Quote(Wide(a));

    STARTUPINFOW si {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi {};
    // CREATE_NO_WINDOW: the game is a console program; this keeps its console window from showing
    if (!CreateProcessW(game.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, gameDir.c_str(), &si, &pi)) {
        Message("Couldn't start the game:\n" + Narrow(game));
        return 1;
    }
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);      // stays until the game ends (so stores and tools see it running)
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (code != 0) Message("The game stopped with an error (code " + std::to_string(code) + ").\n\nIts log is in " + saveDir + ".");
    return (int)code;
}
#else
int main(int argc, char** argv)
{
    std::string rel = GamePath();
    if (rel.empty()) { std::fprintf(stderr, "This launcher hasn't been set up for a game.\n"); return 1; }
    char self[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (n <= 0) { std::fprintf(stderr, "Can't find where the launcher is.\n"); return 1; }
    std::string dir(self, (size_t)n);
    dir = dir.substr(0, dir.rfind('/') + 1);
    std::string game = dir + rel;
    std::vector<std::string> args(argv + 1, argv + argc);

    std::string saveDir, notice;
    if (int r = Prepare(dir, saveDir, notice)) return r;
    std::vector<std::string> keyArgs;
    if (!KeyArgs(dir, args, keyArgs))
        return Refuse("This game's files are locked and its key isn't here.\n\nPut its key file next to the launcher, or start it with "
                      "--key-file <file> (or --key <key>).");

    std::vector<std::string> all { game };
    for (const std::string& k : keyArgs) all.push_back(k);
    if (!notice.empty()) { all.push_back("--launcher-notice"); all.push_back(notice); }
    for (const std::string& a : args) all.push_back(a);
    std::vector<char*> cargs;
    for (std::string& a : all) cargs.push_back(&a[0]);
    cargs.push_back(nullptr);
    execv(game.c_str(), cargs.data());                         // the game takes over this process (and its sandbox)
    std::perror(("Can't start the game: " + game).c_str());
    return 127;
}
#endif
