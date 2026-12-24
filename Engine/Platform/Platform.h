// =============================================================================
//  Platform.h  -  Everything that is different between Linux and Windows.
//
//  The rest of the engine only calls these functions.  The real code lives in:
//      Platform/Linux/LinuxOS.cpp          (dlopen, popen, xdg-open ...)
//      Platform/Windows/WindowsOS.cpp      (LoadLibrary, _popen, ShellExecute ...)
//      Platform/Linux/LinuxWindowing.cpp   (Wayland first, X11 fallback)
//      Platform/Windows/WindowsWindowing.cpp (Win32: DPI, dark title bar)
//      Platform/Linux/LinuxCrash.cpp       (signal handler, backtrace, gdb core dump)
//      Platform/Windows/WindowsCrash.cpp   (unhandled exception filter, .dmp minidump)
//  The Makefile compiles only the folder for the OS you are building on.
// =============================================================================
#pragma once
#include <string>
#include <cstdio>
#include <vector>

struct GLFWwindow;

namespace BE {
struct ProjectSettings;

namespace Platform {
    // ---- OS ----
    const char* Name();                       // "Linux" / "Windows"
    const char* SharedLibraryExtension();     // ".so"  / ".dll"
    std::string DefaultMakeCommand();         // "make" / "mingw32-make"

    // Load the project's compiled Plugins / GameScripts library.
    // global = let libraries loaded later use this one's symbols (Plugins).
    void* OpenLibrary(const std::string& path, std::string& error, bool global = false);
    // Load a library that's only in memory (a built game's code from its archive). Linux: an in-memory
    // file (memfd) - never written to disk. Windows: a private temp folder (LoadLibrary needs a file).
    // name: e.g. "Plugins.so" (libraries loaded later find each other by these names on Windows).
    void* OpenLibraryFromMemory(const std::string& name, const std::string& bytes, std::string& error, bool global = false);
    void  CloseLibrary(void* handle);
    // The file a loaded library (or the program) lives in, from the address of something in it.
    // The Build tab uses it to ship the Lua / GLFW libraries with a game.
    std::string LibraryPathOf(const void* address);
    void* GetSymbol(void* handle, const char* name);
    void* OpenProgram();                      // handle to the editor itself (for symbols compiled into it)
    // File names to try when loading the Lua 5.4 runtime (differ per distro / OS)
    std::vector<std::string> LuaLibraryCandidates();

    // Run a shell command, wait, and capture stdout+stderr. Returns exit code.
    int  RunCommand(const std::string& command, std::string& output);
    // Start a command and read its (binary) output as it comes (used to decode video / sound with ffmpeg)
    FILE*       OpenReadPipe(const std::string& command);
    int         ClosePipe(FILE* pipe);
    std::string QuoteArg(const std::string& arg);     // safe to put in a command line
    // Full path of a program: as given if it contains a folder, else searched in PATH - only absolute
    // PATH entries, never the current folder (a project can't slip in its own "make" or "ffmpeg").
    // Empty if not found.
    std::string FindProgram(const std::string& name);
    // Windows: C:\Users\me\Game -> /mnt/c/Users/me/Game (how WSL sees a Windows folder). Linux: unchanged.
    std::string WslPath(const std::string& path);
    // Windows build running under Wine / Proton (no WSL there). Linux: false.
    bool UnderWine();
    // Puts a folder first in this program's PATH (and so its child processes'), once
    void PrependToPath(const std::string& dir);
    // Windows: the short (8.3) form of a path with spaces in it ("C:\Users\TESTAD~1\..."), for tools like make that
    // can't take spaces. Elsewhere (or if there's no short form): the path as it is.
    std::string ShortPath(const std::string& path);
    // Sleeps this long, as exactly as the OS allows (Windows: a high-resolution timer, not the 15 ms Sleep tick)
    void SleepSeconds(double seconds);
    // Windows: WSL has at least one Linux installed (asks Windows, instantly - running wsl.exe without WSL waits
    // 60 seconds for a key press). Linux: false.
    bool WslInstalled();
    // "ffmpeg": next to the editor first, else FindProgram. Returned quoted, ready for a command line;
    // empty if it isn't installed.
    std::string FindTool(const std::string& name);
    // Open a file/folder with the user's default app (code editor, file manager).
    // Programs and scripts (.exe .bat .sh .desktop ...) are never run this way: their folder opens instead.
    void OpenExternally(const std::string& path);
    bool IsRunnableFile(const std::string& path);
    // A folder chosen in the system's own dialog: Windows - Explorer's "Select Folder" window; Linux - the
    // desktop's folder picker (XDG portal, else zenity / kdialog / qarma / yad). Waits until the person is done,
    // so call it from a worker thread. Unavailable: this system has no such dialog (the editor shows its own).
    enum class PickResult { Picked, Cancelled, Unavailable };
    PickResult PickFolder(const std::string& title, const std::string& startFolder, std::string& picked);
    // Files: the system's open / save dialog. filterName + extension (".zip") limit what's shown; saving suggests
    // suggestedName in startFolder and adds the extension if it's missing.
    enum class PickKind { Folder, OpenFile, SaveFile };
    PickResult PickPath(PickKind kind, const std::string& title, const std::string& startFolder, std::string& picked,
                        const std::string& filterName = "", const std::string& extension = "",
                        const std::string& suggestedName = "");
    // First thing at startup: Windows stops looking for DLLs in the current folder (the project).
    void HardenProcess();
    // Start another program without waiting for it (arguments are passed as-is, no shell).
    // shareLogs: its printed lines appear in this program's Logs (good for helpers that live
    // shorter than us); otherwise it prints to the terminal we were started from.
    // Returns false if it couldn't be started.
    bool LaunchProcess(const std::string& program, const std::vector<std::string>& args, bool shareLogs = false);
    std::string ExecutablePath();            // full path of the running editor / game
    std::string ExecutableDirectory();
    std::string UserConfigDirectory();       // ~/.config/BrickEngine  /  %APPDATA%\BrickEngine
    std::vector<std::string> UIFontCandidates();   // nice system fonts for the editor UI

    // ---- printf / std::cout capture ----
    // Redirects this process's stdout and stderr into the Logs panel:
    // stdout (printf, std::cout) -> Info,  stderr (std::cerr) -> Error.
    void StartOutputCapture();

    // ---- Crashes ----
    // reportStem: e.g. "Log/Editor_2026-12-05_16-41-03" -> writes <stem>_crash.txt (with the end of the log) and a
    // memory dump (<stem>_crash.dmp on Windows - small; Linux: <stem>_crash.core + every thread's stack through gdb,
    // only with debugger - the editor. A game's could take minutes with a GPU driver loaded, the window hanging).
    void InstallCrashHandler(const std::string& reportStem, const std::string& logPath, bool debugger = true);
    // The watchdog's freeze report: header + the main thread's call stack (everyThread: every thread's) into path.
    // Called from the watchdog's own thread while the main thread is stuck.
    bool WriteFreezeReport(const std::string& path, const std::string& header, bool everyThread);

    // ---- Graphics cards ----
    struct PciGpu {
        unsigned vendorId = 0, deviceId = 0;
        std::string slot;          // Linux: PCI address "0000:01:00.0"; Windows: adapter name
        std::string driver;        // Linux: kernel driver (nvidia, amdgpu, i915, xe, nouveau ...)
        bool primary = false;      // the card the computer started on
    };
    std::vector<PciGpu> ListGpus();
    // Before glfwInit: run OpenGL on a graphics card. preference: 0 = the computer's default,
    // 1 = power saving (integrated), 2 = high performance (dedicated). card: a specific one, or null.
    // Linux: DRI_PRIME (Mesa) / NVIDIA PRIME render offload. Windows: the per-app GPU preference
    // (Settings > System > Display > Graphics), which Windows applies when the program starts.
    void PreferGpu(int preference, const PciGpu* card);

    // ---- Window system (only used by the editor/player window) ----
    void        ConfigureWindowSystem(const ProjectSettings& settings);  // before glfwInit
    void        ApplyWindowHints(const ProjectSettings& settings);       // before glfwCreateWindow
    void        OnWindowCreated(GLFWwindow* window, const ProjectSettings& settings);
    const char* WindowSystemName();                                      // "Wayland" / "X11" / "Win32"
}
} // namespace BE
