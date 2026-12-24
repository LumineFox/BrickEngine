// Windows implementation of the OS functions in Platform.h
#if defined(_WIN32)
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <io.h>
#include <fcntl.h>
#include <thread>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <algorithm>

namespace BE {
namespace Platform {

static std::wstring Widen(const std::string& s)
{
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::string Narrow(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

const char* Name()                   { return "Windows"; }
const char* SharedLibraryExtension() { return ".dll"; }
std::string DefaultMakeCommand()     { return "mingw32-make"; }   // MSYS2 / MinGW-w64 (used when WSL isn't there)

std::string WslPath(const std::string& win)
{
    std::string p = win;
    for (char& c : p) if (c == '\\') c = '/';
    if (p.size() >= 2 && p[1] == ':') {
        char drive = (char)std::tolower((unsigned char)p[0]);
        p = (drive == 'z' && UnderWine()) ? p.substr(2) : "/mnt/" + std::string(1, drive) + p.substr(2);   // Wine's Z: is /
    }
    return p;
}

std::string ShortPath(const std::string& path)
{
    if (path.find(' ') == std::string::npos) return path;
    std::wstring w = Widen(path);
    DWORD n = GetShortPathNameW(w.c_str(), nullptr, 0);
    if (n == 0) return path;                                  // no 8.3 names on this drive
    std::wstring shortPath(n, L'\0');
    n = GetShortPathNameW(w.c_str(), &shortPath[0], n);
    if (n == 0) return path;
    shortPath.resize(n);
    std::string out = Narrow(shortPath);
    for (char& c : out) if (c == '\\') c = '/';
    return out.find(' ') == std::string::npos ? out : path;
}

void SleepSeconds(double seconds)
{
    if (seconds <= 0.0) return;
    // A high-resolution waitable timer (Windows 10 1803+) sleeps to well under a millisecond; older Windows gets a
    // normal timer. Plain Sleep() rounds up to the 15.6 ms system tick, which would wreck an FPS limit.
    static HANDLE timer = [] {
        HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
        return t ? t : CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }();
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(seconds * 1e7);          // relative, in 100 ns steps
    if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE);
    else Sleep((DWORD)(seconds * 1000.0));
}

void PrependToPath(const std::string& dir)
{
    std::wstring d = Widen(dir);
    for (wchar_t& c : d) if (c == L'/') c = L'\\';
    wchar_t buf[32767];
    DWORD n = GetEnvironmentVariableW(L"PATH", buf, 32767);
    std::wstring path = n > 0 && n < 32767 ? std::wstring(buf, n) : L"";
    if (path == d || path.rfind(d + L";", 0) == 0) return;
    SetEnvironmentVariableW(L"PATH", (d + (path.empty() ? L"" : L";" + path)).c_str());
}

bool WslInstalled()
{
    // Each installed Linux of WSL is a subkey here (Ubuntu, Debian, ...)
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Lxss", 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD subkeys = 0;
    bool any = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &subkeys, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS && subkeys > 0;
    RegCloseKey(key);
    return any && !FindProgram("wsl").empty();
}

bool UnderWine()
{
    static int wine = -1;
    if (wine < 0) {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        wine = (ntdll && GetProcAddress(ntdll, "wine_get_version")) ? 1 : 0;
    }
    return wine == 1;
}

void* OpenLibrary(const std::string& path, std::string& error, bool /*global*/)
{
    // ALTERED_SEARCH_PATH: GameScripts.dll finds Plugins.dll in its own folder
    HMODULE h = LoadLibraryExW(Widen(path).c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) error = "LoadLibrary failed, error code " + std::to_string(GetLastError());
    return (void*)h;
}

void* OpenLibraryFromMemory(const std::string& name, const std::string& bytes, std::string& error, bool global)
{
    // Windows can only load a DLL from a file: a private folder per run (GameScripts.dll finds Plugins.dll next to it)
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    static bool cleaned = false;
    if (!cleaned) {             // folders left by earlier runs: their DLLs aren't locked any more, so they go
        cleaned = true;
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((std::wstring(tmp) + L"BrickGame_*").c_str(), &d);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
                std::wstring old = std::wstring(tmp) + d.cFileName;
                WIN32_FIND_DATAW f;
                HANDLE hf = FindFirstFileW((old + L"\\*.dll").c_str(), &f);
                if (hf != INVALID_HANDLE_VALUE) {
                    do { DeleteFileW((old + L"\\" + f.cFileName).c_str()); } while (FindNextFileW(hf, &f));
                    FindClose(hf);
                }
                RemoveDirectoryW(old.c_str());     // fails (and stays) while that game still runs
            } while (FindNextFileW(h, &d));
            FindClose(h);
        }
    }
    std::wstring dir = std::wstring(tmp) + L"BrickGame_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring file = dir + L"\\" + Widen(name);
    HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (f == INVALID_HANDLE_VALUE) { error = "can't write " + Narrow(file); return nullptr; }
    DWORD written = 0;
    BOOL ok = WriteFile(f, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(f);
    if (!ok || written != bytes.size()) { error = "can't write " + Narrow(file); return nullptr; }
    MoveFileExW(file.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);   // removed at the latest on the next restart
    return OpenLibrary(Narrow(file), error, global);
}

std::string LibraryPathOf(const void* address)
{
    HMODULE m = nullptr;
    if (!address || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                        (LPCWSTR)address, &m)) return std::string();
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(m, buf, MAX_PATH);
    return Narrow(std::wstring(buf, n));
}

void  CloseLibrary(void* handle)                { if (handle) FreeLibrary((HMODULE)handle); }
void* GetSymbol(void* handle, const char* name) { return (void*)GetProcAddress((HMODULE)handle, name); }
void* OpenProgram()                             { return (void*)GetModuleHandleW(nullptr); }

std::vector<std::string> LuaLibraryCandidates()
{
    // Put lua54.dll next to BrickEditor.exe, or install it (MSYS2: pacman -S mingw-w64-x86_64-lua)
    return { "lua54.dll", "lua5.4.dll", "liblua54.dll", "liblua.dll", "lua.dll" };
}

// cmd.exe needs the whole line in quotes when it holds quoted paths
FILE* OpenReadPipe(const std::string& command) { return _popen(("\"" + command + "\"").c_str(), "rb"); }
int   ClosePipe(FILE* pipe)                     { return pipe ? _pclose(pipe) : -1; }

// Quotes one argument the way Windows programs split their command line (CommandLineToArgvW / the C runtime):
// backslashes are only special in front of a quote, so those (and a trailing run) are doubled.
std::string QuoteArg(const std::string& a)
{
    std::string out = "\"";
    size_t slashes = 0;
    for (char c : a) {
        if (c == '\\') { ++slashes; continue; }
        if (c == '"') out.append(slashes * 2 + 1, '\\');
        else          out.append(slashes, '\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, '\\');
    return out + "\"";
}

static bool IsFile(const std::wstring& p)
{
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string FindProgram(const std::string& name)
{
    if (name.empty()) return std::string();
    bool hasExt = name.find('.', name.find_last_of("/\\") == std::string::npos ? 0 : name.find_last_of("/\\")) != std::string::npos;
    if (name.find_first_of("/\\:") != std::string::npos) {           // a path: use it as given
        if (IsFile(Widen(name))) return name;
        if (!hasExt && IsFile(Widen(name + ".exe"))) return name + ".exe";
        return std::string();
    }
    // PATH only - cmd.exe and CreateProcess would look in the current folder (the project) first
    DWORD n = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring path(n, L'\0');
    if (n) path.resize(GetEnvironmentVariableW(L"PATH", &path[0], n));
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find(L';', start);
        std::wstring dir = path.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
        if (dir.size() >= 2 && dir.front() == L'"' && dir.back() == L'"') dir = dir.substr(1, dir.size() - 2);
        bool absolute = (dir.size() >= 3 && dir[1] == L':' && (dir[2] == L'\\' || dir[2] == L'/')) ||
                        (dir.size() >= 2 && dir[0] == L'\\' && dir[1] == L'\\');
        if (absolute) {
            std::wstring full = dir + L"\\" + Widen(name);
            if (hasExt && IsFile(full)) return Narrow(full);
            if (!hasExt && IsFile(full + L".exe")) return Narrow(full + L".exe");
        }
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    return std::string();
}

std::string FindTool(const std::string& name)
{
    std::string local = ExecutableDirectory() + "\\" + name + ".exe";
    if (GetFileAttributesA(local.c_str()) != INVALID_FILE_ATTRIBUTES) return QuoteArg(local);
    std::string found = FindProgram(name);
    return found.empty() ? std::string() : QuoteArg(found);
}

int RunCommand(const std::string& command, std::string& output)
{
    output.clear();
    static bool utf8 = (SetEnvironmentVariableW(L"WSL_UTF8", L"1"), true);   // newer wsl.exe: its messages in UTF-8
    (void)utf8;
    // the whole line in quotes: cmd.exe strips one pair when the line starts with a quoted program.
    // < NUL: nothing ever waits for a key press (e.g. wsl.exe's "Press any key to install").
    FILE* pipe = _popen(("\"" + command + " < NUL 2>&1\"").c_str(), "rb");
    if (!pipe) { output = "Could not start: " + command; return -1; }
    char buffer[4096];
    size_t n;
    while ((n = fread(buffer, 1, sizeof(buffer), pipe)) > 0) output.append(buffer, n);
    int code = _pclose(pipe);
    // older wsl.exe writes its own messages in UTF-16: turn them into normal text
    size_t zeros = 0;
    for (size_t i = 1; i < output.size(); i += 2) if (output[i] == 0) ++zeros;
    if (output.size() >= 4 && zeros * 4 >= output.size()) {
        std::wstring w((const wchar_t*)output.data(), output.size() / 2);
        if (!w.empty() && w[0] == 0xFEFF) w.erase(0, 1);
        int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string text(len > 0 ? len : 0, '\0');
        if (len > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &text[0], len, nullptr, nullptr);
        output = text;
    }
    output.erase(std::remove(output.begin(), output.end(), '\r'), output.end());
    return code;
}

// Files that would be RUN (not shown) if opened with the default app
bool IsRunnableFile(const std::string& path)
{
    std::string ext;
    size_t slash = path.find_last_of("/\\"), dot = path.find_last_of('.');
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) ext = path.substr(dot);
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    static const char* runnable[] = { ".exe", ".com", ".bat", ".cmd", ".scr", ".msi", ".msp", ".lnk", ".pif", ".cpl", ".hta",
        ".vbs", ".vbe", ".js", ".jse", ".wsf", ".wsh", ".ps1", ".psm1", ".reg", ".jar", ".url", ".appref-ms", ".application",
        ".desktop", ".sh", ".bash", ".zsh", ".run", ".appimage", ".deb", ".rpm", ".py", ".pl", ".command", ".so", ".dll" };
    for (const char* r : runnable) if (ext == r) return true;
    return false;
}

void HardenProcess()
{
    // DLLs are never loaded from the current folder (the open project): no "DLL planting".
    SetDllDirectoryW(L"");
    // SearchPath() looks in system folders before the current one
    SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT);
}

void OpenExternally(const std::string& path)
{
    // "Open" on a program or script would RUN it: show it in its folder instead
    if (IsRunnableFile(path)) {
        Log::Warn("Not opening %s directly (it's a program or script) - showing its folder instead.", path.c_str());
        std::wstring args = L"/select,\"" + Widen(path) + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        return;
    }
    ShellExecuteW(nullptr, L"open", Widen(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool LaunchProcess(const std::string& program, const std::vector<std::string>& args, bool /*shareLogs*/)
{
    std::string cmd = QuoteArg(program);
    for (const std::string& a : args) cmd += " " + QuoteArg(a);
    std::wstring wcmd = Widen(cmd);
    std::wstring wprogram = Widen(program);
    STARTUPINFOW si {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi {};
    // the program is named exactly (no search through the current folder)
    if (!CreateProcessW(wprogram.c_str(), &wcmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

std::string ExecutablePath()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return Narrow(std::wstring(buf, n));
}

std::string ExecutableDirectory()
{
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::string s = Narrow(std::wstring(buf, n));
    size_t slash = s.find_last_of("\\/");
    return slash == std::string::npos ? "." : s.substr(0, slash);
}

std::string UserConfigDirectory()
{
    const char* appdata = std::getenv("APPDATA");
    return std::string(appdata ? appdata : ".") + "\\BrickEngine";
}

std::vector<std::string> UIFontCandidates()
{
    return { "C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\arial.ttf" };
}

// Reads a pipe forever and turns every line into a log entry
static void PumpPipe(int fd, LogLevel level)
{
    std::string pending;
    char buf[1024];
    for (;;) {
        int n = _read(fd, buf, sizeof(buf));
        if (n <= 0) break;
        pending.append(buf, (size_t)n);
        size_t nl;
        while ((nl = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, nl);
            pending.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            Log::WriteCaptured(level, line);
        }
    }
}

void StartOutputCapture()
{
    int outPipe[2], errPipe[2];
    if (_pipe(outPipe, 65536, _O_BINARY) != 0 || _pipe(errPipe, 65536, _O_BINARY) != 0) return;
    int realOut = _dup(1), realErr = _dup(2);   // -1 when started without a console: fine
    FILE* echoOut = realOut >= 0 ? _fdopen(realOut, "w") : nullptr;
    FILE* echoErr = realErr >= 0 ? _fdopen(realErr, "w") : nullptr;
    Log::SetEchoStreams(echoOut ? echoOut : fopen("NUL", "w"), echoErr ? echoErr : fopen("NUL", "w"));
    std::fflush(stdout);
    std::fflush(stderr);
    _dup2(outPipe[1], 1);
    _dup2(errPipe[1], 2);
    setvbuf(stdout, nullptr, _IONBF, 0);   // Windows CRT has no line buffering: unbuffered
    setvbuf(stderr, nullptr, _IONBF, 0);
    std::thread(PumpPipe, outPipe[0], LogLevel::Info).detach();
    std::thread(PumpPipe, errPipe[0], LogLevel::Error).detach();
}

} // namespace Platform
} // namespace BE
#endif
