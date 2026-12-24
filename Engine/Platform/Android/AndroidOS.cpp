// Android implementation of Platform.h (games only: there's no editor on Android, so building, running
// programs and opening files do nothing here).
#if defined(__ANDROID__)
#include "Platform/Platform.h"
#include "Platform/Android/AndroidApp.h"
#include "Core/Log.h"
#include <android/dlext.h>
#include <android/log.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <chrono>

namespace BE {
namespace Platform {

const char* Name()                   { return "Android"; }
const char* SharedLibraryExtension() { return ".so"; }
std::string DefaultMakeCommand()     { return "make"; }
std::string WslPath(const std::string& path) { return path; }
bool UnderWine()                     { return false; }
bool WslInstalled()                  { return false; }
void PrependToPath(const std::string&) {}
std::string ShortPath(const std::string& path) { return path; }
void SleepSeconds(double seconds)    { if (seconds > 0.0) std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); }

// Android finds an app's own libraries (lib/<abi>/ in the APK) by their file name
void* OpenLibrary(const std::string& path, std::string& error, bool global)
{
    void* h = dlopen(path.c_str(), RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL));
    if (!h) { const char* e = dlerror(); error = e ? e : "dlopen failed"; }
    return h;
}
void  CloseLibrary(void* handle)                { if (handle) dlclose(handle); }
void* GetSymbol(void* handle, const char* name) { return dlsym(handle, name); }

void* OpenLibraryFromMemory(const std::string& name, const std::string& bytes, std::string& error, bool global)
{
    int fd = (int)syscall(__NR_memfd_create, name.c_str(), 1u /*MFD_CLOEXEC*/);
    if (fd < 0) { error = "memfd_create failed"; return nullptr; }
    size_t done = 0;
    while (done < bytes.size()) {
        ssize_t n = write(fd, bytes.data() + done, bytes.size() - done);
        if (n <= 0) { close(fd); error = "couldn't write the library to memory"; return nullptr; }
        done += (size_t)n;
    }
    android_dlextinfo info {};
    info.flags = ANDROID_DLEXT_USE_LIBRARY_FD;
    info.library_fd = fd;
    void* h = android_dlopen_ext(name.c_str(), RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL), &info);
    close(fd);
    if (!h) { const char* e = dlerror(); error = e ? e : "android_dlopen_ext failed"; }
    return h;
}

std::string LibraryPathOf(const void* address)
{
    Dl_info info {};
    return dladdr(address, &info) && info.dli_fname ? info.dli_fname : "";
}
void* OpenProgram() { return dlopen("libBrickEngine.so", RTLD_NOW | RTLD_NOLOAD); }
std::vector<std::string> LuaLibraryCandidates() { return {}; }    // Lua is built into the engine

int   RunCommand(const std::string&, std::string& output) { output = "running programs isn't available on Android"; return -1; }
FILE* OpenReadPipe(const std::string&) { return nullptr; }
int   ClosePipe(FILE* pipe) { return pipe ? pclose(pipe) : -1; }
std::string QuoteArg(const std::string& a)
{
    std::string q = "'";
    for (char c : a) { if (c == '\'') q += "'\\''"; else q += c; }
    return q + "'";
}
std::string FindProgram(const std::string&) { return ""; }
std::string FindTool(const std::string&)    { return ""; }       // no ffmpeg on Android (yet): WAV + GIF only
bool IsRunnableFile(const std::string&)     { return true; }
void OpenExternally(const std::string&)     {}
void HardenProcess()                         {}
bool LaunchProcess(const std::string&, const std::vector<std::string>&, bool) { return false; }

std::string ExecutablePath()      { return LibraryPathOf((const void*)&ExecutablePath); }   // libBrickEngine.so
std::string ExecutableDirectory()
{
    std::string p = ExecutablePath();
    size_t slash = p.find_last_of('/');
    return slash == std::string::npos ? "." : p.substr(0, slash);
}
PickResult PickFolder(const std::string&, const std::string&, std::string&) { return PickResult::Unavailable; }   // (no editor on a phone)
PickResult PickPath(PickKind, const std::string&, const std::string&, std::string&, const std::string&, const std::string&,
                    const std::string&) { return PickResult::Unavailable; }

std::string UserConfigDirectory() { return AndroidApp::InternalDataPath() + "/BrickEngine"; }
std::vector<std::string> UIFontCandidates() { return { "/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf", "/system/fonts/DroidSans.ttf" }; }

// printf / std::cout -> the Logs (and so logcat): stdout and stderr go nowhere on Android otherwise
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
            Log::WriteCaptured(level, line);
        }
    }
}

void StartOutputCapture()
{
    int outPipe[2], errPipe[2];
    if (pipe(outPipe) != 0 || pipe(errPipe) != 0) return;
    Log::SetEchoStreams(fopen("/dev/null", "w"), fopen("/dev/null", "w"));   // Log writes to logcat itself
    dup2(outPipe[1], 1);
    dup2(errPipe[1], 2);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    std::thread(PumpPipe, outPipe[0], LogLevel::Info).detach();
    std::thread(PumpPipe, errPipe[0], LogLevel::Error).detach();
}

// Android writes a crash report of its own (logcat / tombstones; adb logcat shows the backtrace)
void InstallCrashHandler(const std::string&, const std::string&, bool) {}
bool WriteFreezeReport(const std::string&, const std::string&, bool) { return false; }   // (Android shows its own "isn't responding")

std::vector<PciGpu> ListGpus() { return {}; }
void PreferGpu(int, const PciGpu*) {}

void        ConfigureWindowSystem(const ProjectSettings&) {}
void        ApplyWindowHints(const ProjectSettings&) {}
void        OnWindowCreated(GLFWwindow*, const ProjectSettings&) {}
const char* WindowSystemName() { return "Android"; }

} // namespace Platform

// The new-project template isn't built into Android games (Engine/Project/EmbeddedTemplate.cpp isn't compiled)
namespace Project {
const unsigned char* EmbeddedTemplate(size_t& size) { size = 0; return nullptr; }
}
} // namespace BE
#endif
