#include "Platform/Sandbox.h"
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <vector>
#include <filesystem>
#if defined(_WIN32)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <userenv.h>
  #include <aclapi.h>
  #include <sddl.h>
#elif defined(__linux__)
  #include <fcntl.h>
  #include <unistd.h>
  #include <sys/stat.h>
  #include <sys/prctl.h>
  #include <sys/syscall.h>
#endif

namespace fs = std::filesystem;

namespace BE {
namespace Sandbox {

bool Wanted(bool buildSetting, const std::string& exePath)
{
    if (buildSetting) return true;
    std::error_code ec;
    fs::path dir = fs::path(exePath).parent_path();
    if (fs::exists(dir / "Sandbox.on", ec)) return true;
    // a launcher build: the game is in <Game>_Data, the launcher (and Sandbox.on) one folder up
    std::string folder = dir.filename().string();
    if (folder.size() > 5 && folder.compare(folder.size() - 5, 5, "_Data") == 0 && fs::exists(dir.parent_path() / "Sandbox.on", ec)) return true;
    // an AppImage: next to the .AppImage file (the runtime says where it is)
    if (const char* appImage = std::getenv("APPIMAGE"))
        if (*appImage && fs::exists(fs::path(appImage).parent_path() / "Sandbox.on", ec)) return true;
    return false;
}

#if defined(_WIN32)
namespace {
    std::wstring Wide(const std::string& s)
    {
        int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        std::wstring w((size_t)n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
        return w;
    }
    bool InAppContainer()
    {
        HANDLE token = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
        DWORD is = 0, size = 0;
        bool ok = GetTokenInformation(token, TokenIsAppContainer, &is, sizeof(is), &size) && is;
        CloseHandle(token);
        return ok;
    }
    bool Grant(const std::wstring& path, PSID sid, DWORD access)
    {
        PACL oldDacl = nullptr, newDacl = nullptr;
        PSECURITY_DESCRIPTOR sd = nullptr;
        if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &oldDacl, nullptr, &sd) != ERROR_SUCCESS) return false;
        EXPLICIT_ACCESS_W ea {};
        ea.grfAccessPermissions = access;
        ea.grfAccessMode = GRANT_ACCESS;
        ea.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        ea.Trustee.TrusteeForm = TRUSTEE_IS_SID;
        ea.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
        ea.Trustee.ptstrName = (LPWSTR)sid;
        bool ok = SetEntriesInAclW(1, &ea, oldDacl, &newDacl) == ERROR_SUCCESS &&
                  SetNamedSecurityInfoW((LPWSTR)path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, newDacl, nullptr) == ERROR_SUCCESS;
        if (newDacl) LocalFree(newDacl);
        if (sd) LocalFree(sd);
        return ok;
    }
}

bool Enter(const std::string& gameDir, const std::string& saveDir, bool vr, int, char**, bool& relaunched, int& relaunchExit, std::string& why)
{
    relaunched = false;
    if (InAppContainer()) return true;                       // this is the sandboxed copy
    // VR headsets' software (SteamVR, Meta, Virtual Desktop...) talks to its own service through shared memory
    // and pipes that Windows hides from an AppContainer - VR can't work inside one, so VR is the one exception
    if (vr) { why = "VR is on: headset software can't run inside a Windows sandbox"; return false; }
    std::wstring name = L"BrickEngine.Game.";
    for (wchar_t c : Wide(fs::path(saveDir).filename().string())) name += (iswalnum(c) && c < 128) ? c : L'_';
    if (name.size() > 64) name.resize(64);
    PSID sid = nullptr;
    HRESULT hr = CreateAppContainerProfile(name.c_str(), name.c_str(), L"A Brick Engine game in its sandbox", nullptr, 0, &sid);
    if (hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) hr = DeriveAppContainerSidFromAppContainerName(name.c_str(), &sid);
    if (FAILED(hr) || !sid) { why = "this Windows can't make an AppContainer"; return false; }
    std::error_code ec;
    fs::create_directories(fs::path(saveDir) / "Cache", ec);
    if (!Grant(Wide(gameDir), sid, GENERIC_READ | GENERIC_EXECUTE)) { why = "couldn't let the sandbox read the game's folder"; return false; }
    if (!Grant(Wide(saveDir), sid, GENERIC_ALL)) { why = "couldn't let the sandbox write the save folder"; return false; }

    PSID internet = nullptr, lan = nullptr;
    ConvertStringSidToSidW(L"S-1-15-3-1", &internet);       // internetClient
    ConvertStringSidToSidW(L"S-1-15-3-3", &lan);            // privateNetworkClientServer (LAN multiplayer)
    SID_AND_ATTRIBUTES caps[2] = { { internet, SE_GROUP_ENABLED }, { lan, SE_GROUP_ENABLED } };
    SECURITY_CAPABILITIES sc {};
    sc.AppContainerSid = sid;
    sc.Capabilities = caps;
    sc.CapabilityCount = (internet && lan) ? 2 : 0;
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> attrs(size);
    auto list = (LPPROC_THREAD_ATTRIBUTE_LIST)attrs.data();
    if (!InitializeProcThreadAttributeList(list, 1, 0, &size) ||
        !UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &sc, sizeof(sc), nullptr, nullptr)) {
        why = "couldn't set up the sandbox";
        return false;
    }
    SetEnvironmentVariableW(L"BRICK_CACHE_DIR", Wide(saveDir + "\\Cache").c_str());
    wchar_t self[32768];
    DWORD n = GetModuleFileNameW(nullptr, self, 32768);
    std::wstring exe(self, n), cmd = GetCommandLineW();
    STARTUPINFOEXW si {};
    si.StartupInfo.cb = sizeof(si);
    si.lpAttributeList = list;
    PROCESS_INFORMATION pi {};
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT, nullptr, Wide(gameDir).c_str(), &si.StartupInfo, &pi)) {
        why = "Windows wouldn't start the game in its sandbox (error " + std::to_string(GetLastError()) + ")";
        DeleteProcThreadAttributeList(list);
        return false;
    }
    DeleteProcThreadAttributeList(list);
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    relaunched = true;
    relaunchExit = (int)code;
    return true;
}

#elif defined(__linux__) && !defined(__ANDROID__)
namespace {
    // Landlock's structures and calls, here so the engine builds with older kernel headers too
    struct LlRuleset { uint64_t handled_access_fs; };
    struct __attribute__((packed)) LlPathBeneath { uint64_t allowed_access; int32_t parent_fd; };
    enum : uint64_t {
        LL_EXECUTE = 1ull << 0, LL_WRITE_FILE = 1ull << 1, LL_READ_FILE = 1ull << 2, LL_READ_DIR = 1ull << 3,
        LL_REMOVE_DIR = 1ull << 4, LL_REMOVE_FILE = 1ull << 5, LL_MAKE_CHAR = 1ull << 6, LL_MAKE_DIR = 1ull << 7,
        LL_MAKE_REG = 1ull << 8, LL_MAKE_SOCK = 1ull << 9, LL_MAKE_FIFO = 1ull << 10, LL_MAKE_BLOCK = 1ull << 11,
        LL_MAKE_SYM = 1ull << 12, LL_REFER = 1ull << 13, LL_TRUNCATE = 1ull << 14,
    };
    const long kCreateRuleset = 444, kAddRule = 445, kRestrictSelf = 446;   // the same on every Linux architecture

    std::string Env(const char* name) { const char* v = std::getenv(name); return v ? v : ""; }
    std::string ReadText(const fs::path& p)
    {
        std::string text;
        if (FILE* f = std::fopen(p.c_str(), "rb")) {
            char buf[4096];
            for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < (1u << 20);) text.append(buf, n);
            std::fclose(f);
        }
        return text;
    }
    // the JSON strings after "key": a single "..." or a [ "...", ... ] list (manifests are small and simple)
    std::vector<std::string> JsonStrings(const std::string& text, const char* key)
    {
        std::vector<std::string> out;
        size_t i = text.find(std::string("\"") + key + "\"");
        if (i == std::string::npos || (i = text.find(':', i)) == std::string::npos) return out;
        auto skip = [&] { while (i < text.size() && std::strchr(" \t\r\n,", text[i])) ++i; };
        auto str = [&] {                                        // at the opening quote
            std::string v;
            for (++i; i < text.size() && text[i] != '"'; ++i) {
                if (text[i] == '\\' && i + 1 < text.size()) ++i;    // \" \\ \/
                v += text[i];
            }
            ++i;
            out.push_back(v);
        };
        ++i; skip();
        if (i < text.size() && text[i] == '"') str();
        else if (i < text.size() && text[i] == '[')
            for (++i, skip(); i < text.size() && text[i] == '"'; skip()) str();
        return out;
    }

    struct VRPath { std::string path; bool write; };
    // What VR needs: the runtime's files (read and run) and SteamVR's log and settings folders (write).
    // Connecting to a runtime's socket ($XDG_RUNTIME_DIR/wivrn/comp_ipc, monado_comp_ipc) isn't limited by Landlock.
    std::vector<VRPath> VRPaths()
    {
        std::vector<VRPath> out;
        std::error_code ec;
        auto add = [&](const fs::path& p, bool write) { if (!p.empty() && fs::exists(p, ec)) out.push_back({ p.string(), write }); };
        std::string home = Env("HOME");
        fs::path config = Env("XDG_CONFIG_HOME").empty() ? fs::path(home) / ".config" : fs::path(Env("XDG_CONFIG_HOME"));
        fs::path data   = Env("XDG_DATA_HOME").empty()   ? fs::path(home) / ".local/share" : fs::path(Env("XDG_DATA_HOME"));
        std::string dirs = Env("XDG_CONFIG_DIRS").empty() ? "/etc/xdg" : Env("XDG_CONFIG_DIRS");

        // the runtime manifest, where the OpenXR loader looks for it (Steam's container may point XR_RUNTIME_JSON
        // or XDG_CONFIG_DIRS at its own copy - read here, so wherever it is)
        std::vector<fs::path> manifests;
        if (!Env("XR_RUNTIME_JSON").empty()) manifests.push_back(Env("XR_RUNTIME_JSON"));
        manifests.push_back(config / "openxr/1/active_runtime.json");
        for (size_t a = 0; a <= dirs.size();) {
            size_t b = dirs.find(':', a); if (b == std::string::npos) b = dirs.size();
            if (b > a) manifests.push_back(fs::path(dirs.substr(a, b - a)) / "openxr/1/active_runtime.json");
            a = b + 1;
        }
        manifests.push_back("/etc/openxr/1/active_runtime.json");
        add(config / "openxr", false);                          // also API layers and the manifest's own folder
        add(data / "openxr", false);
        for (const fs::path& m : manifests) {
            if (!fs::exists(m, ec)) continue;
            add(m.parent_path(), false);
            fs::path real = fs::canonical(m, ec);
            if (ec) { ec.clear(); continue; }
            add(real.parent_path(), false);
            for (const std::string& lib : JsonStrings(ReadText(real), "library_path")) {
                std::vector<fs::path> where;                    // relative to the manifest (as found, and its real place)
                if (fs::path(lib).is_absolute()) where.push_back(lib);
                else { where.push_back(m.parent_path() / lib); where.push_back(real.parent_path() / lib); }
                for (fs::path w : where) {
                    w = fs::weakly_canonical(w, ec);
                    if (ec) { ec.clear(); continue; }
                    add(w.parent_path(), false);
                    add(w.parent_path().parent_path(), false);  // its prefix: libraries and data next to it
                }
            }
            // a flatpak's runtime (WiVRn on Flathub): its whole app folder (the "current/active" links too) and its data
            std::string r = real.string();
            size_t f = r.find("/flatpak/app/");
            if (f != std::string::npos) {
                size_t idEnd = r.find('/', f + 13);
                std::string id = r.substr(f + 13, idEnd == std::string::npos ? std::string::npos : idEnd - f - 13);
                add(r.substr(0, f + 13 + id.size()), false);
                if (!id.empty() && !home.empty()) add(fs::path(home) / ".var/app" / id, false);
            }
        }
        // OpenVR's path file: SteamVR (whose OpenXR part runs inside the game) - its files, its logs and settings
        add(config / "openvr", false);
        std::string vrpath = ReadText(config / "openvr/openvrpaths.vrpath");
        for (const std::string& p : JsonStrings(vrpath, "runtime")) add(p, false);
        for (const std::string& p : JsonStrings(vrpath, "log")) add(p, true);
        for (const std::string& p : JsonStrings(vrpath, "config")) {
            add(p, true);
            fs::path steam = fs::path(p).parent_path();         // .../Steam/config -> Steam (its runtime and tools)
            if (fs::path(p).filename() == "config" && fs::exists(steam / "steamapps", ec)) add(steam, false);
        }
        return out;
    }
}

bool Enter(const std::string& gameDir, const std::string& saveDir, bool vr, int, char**, bool& relaunched, int&, std::string& why)
{
    relaunched = false;
    long abi = syscall(kCreateRuleset, nullptr, 0, 1u /* LANDLOCK_CREATE_RULESET_VERSION */);
    if (abi < 1) { why = "this Linux kernel has no Landlock - it needs 5.13 or newer, with Landlock turned on"; return false; }
    uint64_t all = LL_EXECUTE | LL_WRITE_FILE | LL_READ_FILE | LL_READ_DIR | LL_REMOVE_DIR | LL_REMOVE_FILE | LL_MAKE_CHAR |
                   LL_MAKE_DIR | LL_MAKE_REG | LL_MAKE_SOCK | LL_MAKE_FIFO | LL_MAKE_BLOCK | LL_MAKE_SYM;
    if (abi >= 2) all |= LL_REFER;
    if (abi >= 3) all |= LL_TRUNCATE;
    const uint64_t read = LL_READ_FILE | LL_READ_DIR | LL_EXECUTE;
    const uint64_t fileRights = LL_READ_FILE | LL_EXECUTE | LL_WRITE_FILE | (abi >= 3 ? LL_TRUNCATE : 0);
    LlRuleset rs { all };
    int fd = (int)syscall(kCreateRuleset, &rs, sizeof(rs), 0u);
    if (fd < 0) { why = "Landlock is turned off on this computer"; return false; }
    auto allow = [&](const std::string& path, uint64_t access) {
        int p = open(path.c_str(), O_PATH | O_CLOEXEC);
        if (p < 0) return;                                   // not on this system
        struct stat st {};
        if (fstat(p, &st) == 0 && !S_ISDIR(st.st_mode)) access &= fileRights;
        LlPathBeneath pb { access & all, p };
        syscall(kAddRule, fd, 1 /* LANDLOCK_RULE_PATH_BENEATH */, &pb, 0u);
        close(p);
    };
    // read (and run): the system - libraries, graphics and sound drivers, fonts, settings
    for (const char* sys : { "/usr", "/lib", "/lib32", "/lib64", "/bin", "/sbin", "/etc", "/opt", "/sys", "/proc", "/run",
                             "/var/lib", "/nix", "/snap", "/gnu" })
        allow(sys, read);
    allow("/dev", LL_READ_FILE | LL_WRITE_FILE | LL_READ_DIR);  // the GPU, sound and input devices
    allow("/dev/shm", all);                                     // shared memory (sound servers, graphics)
    allow(gameDir, read);                                       // its own folder: read and run, never change
    std::error_code ec;
    fs::create_directories(fs::path(saveDir) / "Cache", ec);
    allow(saveDir, all);                                        // saves, logs, Settings.json, caches
    if (const char* home = std::getenv("HOME")) {
        std::string h = home;
        for (const char* rel : { "/.Xauthority", "/.local/share/vulkan", "/.config/pulse", "/.icons",
                                 "/.local/share/icons", "/.fonts", "/.local/share/fonts", "/.config/fontconfig", "/.asoundrc" })
            allow(h + rel, read);
    }
    if (const char* xa = std::getenv("XAUTHORITY")) allow(xa, read);
    // VR - the one exception: whatever the OpenXR loader will load (Monado, WiVRn - also its flatpak -, SteamVR,
    // and runtimes Steam's container brings in with PRESSURE_VESSEL_IMPORT_OPENXR_1_RUNTIMES=1)
    if (vr)
        for (const VRPath& v : VRPaths()) allow(v.path, v.write ? all : read);
    // caches (the engine's shader cache, Mesa's, NVIDIA's) go to the save folder: the only place it may write
    std::string cache = saveDir + "/Cache";
    setenv("BRICK_CACHE_DIR", cache.c_str(), 1);
    setenv("XDG_CACHE_HOME", cache.c_str(), 1);
    setenv("__GL_SHADER_DISK_CACHE_PATH", cache.c_str(), 1);
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    bool ok = syscall(kRestrictSelf, fd, 0u) == 0;
    close(fd);
    if (!ok) why = "Landlock refused the rules";
    return ok;
}

#else
bool Enter(const std::string&, const std::string&, bool, int, char**, bool& relaunched, int&, std::string& why)
{
    relaunched = false;
    why = "this system has no sandbox for games (Android already keeps every app in its own)";
    return false;
}
#endif

} // namespace Sandbox
} // namespace BE
