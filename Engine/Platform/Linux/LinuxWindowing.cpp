// Linux window-system setup.  Wayland is the target; X11 is only a fallback.
#if defined(__linux__)
#include "Platform/Platform.h"
#include "Project/ProjectSettings.h"
#include "Core/Log.h"
#include "Core/Png.h"
#include "Platform/WindowIcon.h"
#include "Project/Project.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <cstdlib>
#include <climits>
#include <unistd.h>
#include <filesystem>
#include <fcntl.h>
#include <sys/wait.h>
#include <spawn.h>
#include <fstream>
#include <sstream>

// Runtime platform selection needs GLFW 3.4 or newer.
#if (GLFW_VERSION_MAJOR > 3) || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
  #define BE_GLFW_HAS_PLATFORM_SELECT 1
#else
  #define BE_GLFW_HAS_PLATFORM_SELECT 0
#endif

namespace BE {
namespace Platform {

static const char* g_windowSystem = "Unknown";

void ConfigureWindowSystem(const ProjectSettings& s)
{
#if BE_GLFW_HAS_PLATFORM_SELECT
    const bool waylandSession   = std::getenv("WAYLAND_DISPLAY") != nullptr;
    const bool waylandSupported = glfwPlatformSupported(GLFW_PLATFORM_WAYLAND) == GLFW_TRUE;
    const bool x11Supported     = glfwPlatformSupported(GLFW_PLATFORM_X11) == GLFW_TRUE;

    if (s.linuxDisplay == LinuxDisplay::Wayland) {
        if (waylandSession && waylandSupported) {
            glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
            g_windowSystem = "Wayland";
            return;
        }
        // the desktop decides first: an X11 desktop has no Wayland to use, whatever GLFW supports
        const char* session = std::getenv("XDG_SESSION_TYPE");
        if (!waylandSession)
            Log::Info("This desktop session is %s, not Wayland (WAYLAND_DISPLAY is not set) - using X11.",
                      session && *session ? session : "X11");
        else
            Log::Warn("This is a Wayland desktop but the GLFW the editor loaded has no Wayland support (keep "
                      "libglfw.so.3 from ThirdParty/glfw/linux-x64 next to the editor).");
        if (s.allowX11Fallback && x11Supported) {
            if (waylandSession) Log::Warn("Falling back to X11 (XWayland).");
            glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
            g_windowSystem = "X11";
        }
        return;
    }
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
    g_windowSystem = "X11";
#else
    (void)s;
    Log::Warn("GLFW %d.%d is too old to pick Wayland at runtime - please update to GLFW 3.4+.",
              GLFW_VERSION_MAJOR, GLFW_VERSION_MINOR);
    g_windowSystem = "GLFW default";
#endif
}

void ApplyWindowHints(const ProjectSettings&)
{
#if defined(GLFW_WAYLAND_APP_ID)
    // Lets compositors (Hyprland, KDE, GNOME...) match the window in rules: class "brick-editor"
    glfwWindowHintString(GLFW_WAYLAND_APP_ID, "brick-editor");
#endif
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "brick-editor");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "brick-editor");
}

// ---- Taskbar / app menu icon -------------------------------------------------------------
// Wayland desktops find a window's icon through a .desktop file named after its app id
// ("brick-editor", set in ApplyWindowHints). So the editor keeps one up to date in the user's
// home folder (nothing system-wide, no sudo):
//     ~/.local/share/applications/brick-editor.desktop
//     ~/.local/share/icons/hicolor/<size>x<size>/apps/brick-editor.png   (Editor/Icons/, or the built-in ones)
// It also puts "Brick Engine" in the app menu. Files are only written when they changed
// (e.g. the engine folder moved), so normal starts don't touch the disk.
namespace fs = std::filesystem;

static std::string ReadWholeFile(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

static bool WriteIfDifferent(const fs::path& p, const std::string& content)
{
    std::error_code ec;
    if (fs::exists(p, ec) && ReadWholeFile(p) == content) return false;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary);
    f << content;
    return (bool)f;
}

// Exec= value: quoted, with " ` $ \ escaped, then \ escaped again for the .desktop file itself
static std::string DesktopExecQuote(const std::string& path)
{
    std::string q = "\"";
    for (char c : path) {
        if (c == '"' || c == '`' || c == '$') q += "\\\\";
        else if (c == '\\') q += "\\\\\\";
        q += c;
    }
    return q + "\"";
}

static void InstallDesktopEntry()
{
    const char* home = std::getenv("HOME");
    if (!home || !*home) return;
    const char* xdgData = std::getenv("XDG_DATA_HOME");
    fs::path data = (xdgData && *xdgData) ? fs::path(xdgData) : fs::path(home) / ".local" / "share";

    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return;
    buf[n] = '\0';
    std::string exe(buf);

    bool changed = false;
    fs::path iconDir = fs::path(Project::EngineDirectory()) / "Editor" / "Icons";
    for (int size : { 16, 32, 48, 64, 128, 256 }) {
        fs::path src = iconDir / ("BrickEditor_" + std::to_string(size) + ".png");
        std::error_code ec;
        std::string png;
        if (fs::exists(src, ec)) png = ReadWholeFile(src);
        else for (const auto& icon : WindowIcon::kImages)      // the downloads: the ones built into the editor (up to 64)
            if (icon.size == size) png = MakePng(icon.rgba, size, size);
        if (png.empty()) continue;
        std::string sz = std::to_string(size) + "x" + std::to_string(size);
        changed |= WriteIfDifferent(data / "icons" / "hicolor" / sz / "apps" / "brick-editor.png", png);
    }

    std::string entry =
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Brick Engine\n"
        "Comment=Game engine editor\n"
        "Exec=" + DesktopExecQuote(exe) + " %f\n"
        "Icon=brick-editor\n"
        "Terminal=false\n"
        "Categories=Development;IDE;Game;\n"
        "StartupWMClass=brick-editor\n";
    changed |= WriteIfDifferent(data / "applications" / "brick-editor.desktop", entry);

    if (changed) {
        // lets docks/menus notice the new icon sooner (both are optional; fine if missing)
        std::error_code ec;
        fs::last_write_time(data / "icons" / "hicolor", fs::file_time_type::clock::now(), ec);
        std::string tool = Platform::FindProgram("update-desktop-database");
        if (!tool.empty()) {
            std::string folder = (data / "applications").string();
            char* argv[] = { &tool[0], &folder[0], nullptr };
            posix_spawn_file_actions_t quiet;
            posix_spawn_file_actions_init(&quiet);
            posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0);
            posix_spawn_file_actions_addopen(&quiet, 2, "/dev/null", O_WRONLY, 0);
            pid_t pid;
            if (posix_spawn(&pid, tool.c_str(), &quiet, nullptr, argv, environ) == 0) waitpid(pid, nullptr, 0);   // no shell
            posix_spawn_file_actions_destroy(&quiet);
        }
        Log::Info("Installed the Brick Engine icon + app menu entry: %s", (data / "applications" / "brick-editor.desktop").c_str());
    }
}

void OnWindowCreated(GLFWwindow*, const ProjectSettings&)
{
    InstallDesktopEntry();
#if BE_GLFW_HAS_PLATFORM_SELECT
    int p = glfwGetPlatform();
    g_windowSystem = p == GLFW_PLATFORM_WAYLAND ? "Wayland" : p == GLFW_PLATFORM_X11 ? "X11" : g_windowSystem;
#endif
    Log::Info("Window system: %s", g_windowSystem);
}

const char* WindowSystemName() { return g_windowSystem; }

} // namespace Platform
} // namespace BE
#endif
