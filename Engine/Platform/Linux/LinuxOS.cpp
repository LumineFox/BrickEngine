// Linux implementation of the OS functions in Platform.h
#if defined(__linux__)
#include "Platform/Platform.h"
#include "Core/Log.h"
#include <dlfcn.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <spawn.h>
#include <sys/wait.h>
#include <cstdio>
#include <climits>
#include <csignal>
#include <cstdlib>
#include <cctype>
#include <thread>
#include <chrono>

extern char** environ;

namespace BE {
namespace Platform {

const char* Name()                   { return "Linux"; }
const char* SharedLibraryExtension() { return ".so"; }
std::string DefaultMakeCommand()     { return "make"; }
std::string WslPath(const std::string& path) { return path; }
bool UnderWine()                     { return false; }
bool WslInstalled()                  { return false; }

void PrependToPath(const std::string& dir)
{
    const char* old = getenv("PATH");
    std::string path = old ? old : "";
    if (path == dir || path.rfind(dir + ":", 0) == 0) return;
    setenv("PATH", (dir + (path.empty() ? "" : ":" + path)).c_str(), 1);
}

std::string ShortPath(const std::string& path) { return path; }

void SleepSeconds(double seconds)
{
    if (seconds > 0.0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
}

void* OpenLibrary(const std::string& path, std::string& error, bool global)
{
    // RTLD_NOW: fail immediately if a symbol is missing (clear error message).
    // RTLD_GLOBAL for Plugins so GameScripts can use plugin classes (DynamicBone...).
    void* h = dlopen(path.c_str(), RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL));
    if (!h) { const char* e = dlerror(); error = e ? e : "dlopen failed"; }
    return h;
}

void  CloseLibrary(void* handle)                  { if (handle) dlclose(handle); }
void* GetSymbol(void* handle, const char* name)   { return dlsym(handle, name); }
void* OpenLibraryFromMemory(const std::string& name, const std::string& bytes, std::string& error, bool global)
{
    int fd = memfd_create(name.c_str(), MFD_CLOEXEC);
    if (fd < 0) { error = "memfd_create failed"; return nullptr; }
    size_t done = 0;
    while (done < bytes.size()) {
        ssize_t n = write(fd, bytes.data() + done, bytes.size() - done);
        if (n <= 0) { close(fd); error = "couldn't fill the in-memory file"; return nullptr; }
        done += (size_t)n;
    }
    // The fd stays open: if it were closed, the next library could get the same number, and the loader
    // would think "/proc/self/fd/N" is the library it already has.
    void* h = OpenLibrary("/proc/self/fd/" + std::to_string(fd), error, global);
    if (!h) close(fd);
    return h;
}

std::string LibraryPathOf(const void* address)
{
    Dl_info info {};
    if (!address || !dladdr(address, &info) || !info.dli_fname) return std::string();
    // Inside the program itself: dladdr gives the name it was started with ("./build/BrickEditor"), which
    // stops being valid once the working folder changes - answer with the program's real path instead
    Dl_info self {};
    if (dladdr((const void*)&LibraryPathOf, &self) && self.dli_fbase == info.dli_fbase) return ExecutablePath();
    char real[PATH_MAX];
    return realpath(info.dli_fname, real) ? std::string(real) : std::string(info.dli_fname);
}

void* OpenProgram()                               { return dlopen(nullptr, RTLD_NOW); }

std::vector<std::string> LuaLibraryCandidates()
{
    return { "liblua5.4.so.0",      // Debian / Ubuntu
             "liblua.so.5.4",       // Arch (lua), Fedora
             "liblua5.4.so",        // Arch (lua54)
             "liblua-5.4.so",       // Fedora / openSUSE
             "liblua54.so",
             "liblua.so" };         // whatever "lua" is (version is checked)
}

FILE* OpenReadPipe(const std::string& command) { return popen(command.c_str(), "r"); }
int   ClosePipe(FILE* pipe)                     { return pipe ? pclose(pipe) : -1; }

std::string QuoteArg(const std::string& a)
{
    std::string out = "'";
    for (char c : a) { if (c == '\'') out += "'\\''"; else out += c; }
    return out + "'";
}

std::string FindProgram(const std::string& name)
{
    if (name.empty()) return std::string();
    if (name.find('/') != std::string::npos) return access(name.c_str(), X_OK) == 0 ? name : std::string();
    const char* path = std::getenv("PATH");
    std::string p = path ? path : "/usr/local/bin:/usr/bin:/bin";
    size_t start = 0;
    while (start <= p.size()) {
        size_t end = p.find(':', start);
        std::string dir = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (!dir.empty() && dir[0] == '/') {                  // "" and relative entries mean the current folder: skipped
            std::string full = dir + "/" + name;
            struct stat st {};
            if (stat(full.c_str(), &st) == 0 && S_ISREG(st.st_mode) && access(full.c_str(), X_OK) == 0) return full;
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return std::string();
}

std::string FindTool(const std::string& name)
{
    std::string local = ExecutableDirectory() + "/" + name;
    if (access(local.c_str(), X_OK) == 0) return QuoteArg(local);
    std::string found = FindProgram(name);
    return found.empty() ? std::string() : QuoteArg(found);
}

int RunCommand(const std::string& command, std::string& output)
{
    output.clear();
    FILE* pipe = popen((command + " 2>&1").c_str(), "r");
    if (!pipe) { output = "Could not start: " + command; return -1; }
    char buffer[512];
    while (fgets(buffer, sizeof(buffer), pipe)) output += buffer;
    int status = pclose(pipe);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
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

void OpenExternally(const std::string& path)
{
    // posix_spawnp passes the path as a single argument (no shell, no quoting problems)
    pid_t pid;
    std::string p = path;
    struct stat st {};
    bool file = stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
    bool executable = file && (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) && path.find('.', path.find_last_of('/') + 1) == std::string::npos;
    if (file && (IsRunnableFile(path) || executable)) {
        // the default app for a program/script may RUN it: show its folder instead
        Log::Warn("Not opening %s directly (it's a program or script) - showing its folder instead.", path.c_str());
        size_t slash = p.find_last_of('/');
        p = slash == std::string::npos ? std::string(".") : (slash == 0 ? std::string("/") : p.substr(0, slash));
    }
    if (!p.empty() && p[0] == '-') p = "./" + p;         // never mistaken for an option
    char* argv[] = { (char*)"xdg-open", &p[0], nullptr };
    if (posix_spawnp(&pid, "xdg-open", nullptr, nullptr, argv, environ) == 0)
        std::thread([pid]() { waitpid(pid, nullptr, 0); }).detach();   // reap it without blocking the editor
}

void HardenProcess() {}   // Linux never loads libraries from the current folder

static int g_terminalOut = -1, g_terminalErr = -1;   // stdout/stderr before StartOutputCapture

bool LaunchProcess(const std::string& program, const std::vector<std::string>& args, bool shareLogs)
{
    std::vector<std::string> owned;
    owned.push_back(program);
    owned.insert(owned.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& a : owned) argv.push_back(&a[0]);
    argv.push_back(nullptr);
    // Our stdout/stderr are a pipe into the Logs (StartOutputCapture). A program that outlives us
    // (e.g. the editor restarting itself) must get the real terminal instead, or it would write into
    // a pipe nobody reads once we're gone.
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (!shareLogs && g_terminalOut >= 0 && g_terminalErr >= 0) {
        posix_spawn_file_actions_adddup2(&actions, g_terminalOut, 1);
        posix_spawn_file_actions_adddup2(&actions, g_terminalErr, 2);
    }
    pid_t pid;
    int rc = posix_spawn(&pid, program.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (rc != 0) return false;
    std::thread([pid]() { waitpid(pid, nullptr, 0); }).detach();   // reap it when it exits
    return true;
}

std::string ExecutablePath()
{
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return "";
    buf[n] = '\0';
    return buf;
}

std::string ExecutableDirectory()
{
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return ".";
    buf[n] = '\0';
    std::string s(buf);
    size_t slash = s.find_last_of('/');
    return slash == std::string::npos ? "." : s.substr(0, slash);
}

std::string UserConfigDirectory()
{
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::string(xdg) + "/BrickEngine";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : ".") + "/.config/BrickEngine";
}

std::vector<std::string> UIFontCandidates()
{
    return {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",                 // Arch
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",        // Debian/Ubuntu
        "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",          // Fedora
        "/usr/share/fonts/TTF/DejaVuSans.ttf",                        // Arch
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",            // Debian/Ubuntu
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",          // Fedora
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    };
}

// Reads a pipe forever and turns every line into a log entry
static void PumpPipe(int fd, LogLevel level)
{
    std::string pending;
    char buf[1024];
    for (;;) {
        ssize_t n = read(fd, buf, sizeof(buf));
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
    if (pipe(outPipe) != 0 || pipe(errPipe) != 0) return;
    int realOut = dup(1), realErr = dup(2);
    g_terminalOut = realOut;
    g_terminalErr = realErr;
    signal(SIGPIPE, SIG_IGN);   // writing to a closed pipe/terminal is an error to handle, not a reason to die
    FILE* echoOut = fdopen(realOut, "w");
    FILE* echoErr = fdopen(realErr, "w");
    Log::SetEchoStreams(echoOut, echoErr);      // the log still reaches the terminal
    std::fflush(stdout);
    std::fflush(stderr);
    dup2(outPipe[1], 1);
    dup2(errPipe[1], 2);
    setvbuf(stdout, nullptr, _IOLBF, 0);         // send each printf line right away
    setvbuf(stderr, nullptr, _IONBF, 0);
    std::thread(PumpPipe, outPipe[0], LogLevel::Info).detach();
    std::thread(PumpPipe, errPipe[0], LogLevel::Error).detach();
}

} // namespace Platform
} // namespace BE
#endif
