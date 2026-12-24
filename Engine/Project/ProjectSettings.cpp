#include <cctype>
#include <algorithm>
#include "Project/ProjectSettings.h"
#include "Core/Files.h"
#include "Platform/Platform.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include <sstream>
#include <fstream>
#include <filesystem>
#include "Graphics/GpuCaps.h"
#include "Graphics/GraphicsDevice.h"
#include "Project/QualityLevels.h"
#include "Platform/Hardware.h"

namespace BE {

ProjectSettings& ProjectSettings::Get() { static ProjectSettings s; return s; }

void ProjectSettings::ReflectGeneral(Reflector& r)
{
    r.Field("Product Name", productName);
    r.Field("Company Name", companyName);
    r.Asset("Start Scene", startScene, ".scene");
    r.Enum("Window Popups", popupMode, { "Separate windows", "Full screen (pause the game)" });
    if (!r.IsLoading() && !r.IsSaving())
        r.Info(popupMode == 1
            ? "Window Popup scenes take over the game's screen; the game under them pauses until they close (Back / Escape "
              "closes the top one when its Can Close is on). This is what Android games always do."
            : "Window Popup scenes open in a second desktop window next to the game. Android games show them full screen "
              "instead - pick Full screen to try that on the PC.");
    if (popupMode < 0 || popupMode > 1) popupMode = 0;
    if (r.IsLoading() || r.IsSaving()) r.Field("Template", templateName);
    else if (!templateName.empty()) r.Info(("Template: " + templateName).c_str());
    r.Field("Include VR Libraries", includeVR,
            Tooltip("Builds carry the VR libraries (the OpenXR loader, and the headset entries in Android builds) so the game "
                    "can run on a VR headset. Off: smaller builds without VR. Also in the Build window."));
}

bool ProjectSettings::PopupsFullScreen() const
{
#if defined(__ANDROID__)
    return true;                    // a phone has one screen and no desktop windows
#else
    return popupMode == 1;
#endif
}

const std::vector<std::pair<int, int>>& ProjectSettings::OpenGLVersions()
{
    static const std::vector<std::pair<int, int>> v = { {4, 6}, {4, 5}, {4, 4}, {4, 3}, {4, 2}, {4, 1}, {4, 0}, {3, 3} };
    return v;
}

void ProjectSettings::ReflectGraphics(Reflector& r)
{
    bool all = r.IsLoading() || r.IsSaving();
    r.EnumOf("Graphics API", graphicsApi, { "OpenGL (3.3 - 4.6)", "Vulkan (1.1 - 1.3)" });
    if (graphicsApi == GraphicsAPI::OpenGL || all)
        r.Enum("OpenGL Version", openglVersion, { "Automatic (best the GPU supports)", "4.6", "4.5", "4.4", "4.3", "4.2", "4.1", "4.0", "3.3 (oldest, most compatible)" });
    if (graphicsApi == GraphicsAPI::Vulkan || all)
        r.Enum("Vulkan Version", vulkanVersion, { "Automatic (best the GPU supports)", "1.3", "1.2", "1.1 (oldest, most compatible)" });
    const GpuCaps& g = GpuCaps::Get();
    auto support = [&](bool s) { return g.major == 0 ? "" : s ? "" : "   (this GPU doesn't have it)"; };
    r.Header("GPU features (used automatically when the card has them)");
    if (all) r.Field("Graphics Card", graphicsCard);
    else {
        static std::vector<GraphicsCardChoice> cards = GraphicsCardChoice::List();   // the cards don't change while running
        std::vector<std::string> labels;
        int index = 0;
        for (size_t i = 0; i < cards.size(); ++i) { labels.push_back(cards[i].label); if (cards[i].key == graphicsCard) index = (int)i; }
        int before = index;
        r.EnumList("Graphics Card", index, labels);
        if (index != before) graphicsCard = cards[(size_t)index].key;
    }
    r.Field("GPU Messages In Logs", gpuMessages, Tooltip((std::string("Errors and warnings from the graphics driver (OpenGL 4.3+ / KHR_debug)") + support(g.supportsDebugMessages)).c_str()));
    r.Field("Anisotropic Filtering", useAnisotropic, Tooltip((std::string("Sharper textures at shallow angles (OpenGL 4.6 or the extension)") + support(g.supportsAnisotropic)).c_str()));
    r.Field("Shader Cache", useShaderCache, Tooltip((std::string("Keeps compiled shaders in your user folder (Cache/ShaderCache) so the editor starts faster (OpenGL 4.1+)") + support(g.supportsShaderCache)).c_str()));
    r.Field("Fixed-Size Textures", useTextureStorage, Tooltip((std::string("glTexStorage: textures allocated once (OpenGL 4.2+)") + support(g.supportsTextureStorage)).c_str()));
    r.Header("Display");
    if (r.IsLoading()) {                                     // projects from before: "VSync", and "FPS Limit" as a number (0 = none)
        r.Field("VSync", vsync);
        int old = 0;
        r.Field("FPS Limit", old);                           // (a tick reads as 1)
        limitFrameRate = old > 0;
        if (old > 1) frameRateLimit = old;
    }
    r.Field("Triple Buffering", vsync, Tooltip("On: the game draws as fast as it can and the screen shows the newest finished frame - no tearing, and a late frame "
                                               "doesn't drop you to half the refresh rate like VSync does (what NVIDIA Fast Sync / AMD Enhanced Sync do). The graphics "
                                               "card works harder: use FPS Limit to keep it cool. Best on Vulkan; OpenGL uses it on Wayland and VSync elsewhere.\n"
                                               "Off: every frame is shown at once, it may tear. Scripts: GPU::SetTripleBuffering / GPU.SetTripleBuffering"));
    r.Field("FPS Limit", limitFrameRate, Tooltip("Keep your game and Play mode at Max FPS or below. Saves power and keeps laptops cool. "
                                                 "Scripts: GPU::SetFrameRateLimit / GPU.SetFrameRateLimit"));
    FieldOptions maxFps = Tooltip("Most frames per second while FPS Limit is on - at least 20. A little under your monitor's refresh rate works well (e.g. 141 on 144 Hz).");
    maxFps.readOnly = !all && !limitFrameRate;               // (greyed out while the limit is off)
    r.Field("Max FPS", frameRateLimit, maxFps);
    frameRateLimit = std::max(+GraphicsDevice::kMinFrameRateLimit, std::min(1000, frameRateLimit));
    if (all) return;

    r.Info("Automatic uses the highest version your graphics card supports, and newer features (sharper textures, "
           "shader cache, GPU messages) switch on by themselves. Pick a lower version only if a driver has problems. "
           "Changes apply when the editor starts: press Apply at the top of this page to restart it with them. Graphics Card picks which GPU runs the editor and your game "
           "(laptops often have two: a power-saving one built into the CPU and a fast dedicated one) - check "
           "'Running on' below after a restart to see which one is in use.");
    const GpuCaps& gpu = GpuCaps::Get();
    const GraphicsDevice* running = GraphicsDevice::Active();
    if (running && running->Info().backend == GraphicsBackend::Vulkan) {
        const GraphicsDeviceInfo& d = running->Info();
        r.Info(("Running on: " + d.api + "  -  " + d.deviceName + " (" + d.driver + ")\nUsing: " + gpu.FeatureSummary()).c_str());
    } else if (gpu.major > 0)
        r.Info(("Running on: " + gpu.VersionString() + "  -  " + gpu.renderer + "\nUsing: " + gpu.FeatureSummary()).c_str());
    if (*GraphicsDevice::SyncInUse()) r.Info((std::string("Sync in use: ") + GraphicsDevice::SyncInUse()).c_str());
    const VulkanInfo& vk = VulkanInfo::Probe();
    if (vk.available) r.Info(("Vulkan on this computer: " + std::to_string(vk.major) + "." + std::to_string(vk.minor) + " on " + vk.deviceName +
                              " (" + vk.deviceType + ")\nFeatures this GPU really has: " + vk.FeatureSummary()).c_str());
    else r.Info(("Vulkan on this computer: not available - " + vk.problem).c_str());
    if (graphicsApi == GraphicsAPI::Vulkan)
        r.Info("Vulkan renderer: the editor, Scene/Game views, popup windows and your game all draw with Vulkan. "
               "Shaders stay GLSL (the same files OpenGL uses) and are compiled to SPIR-V by glslang when loaded. "
               "Shader cache, fixed-size textures and GPU messages are OpenGL-only options and are skipped on Vulkan. "
               "If Vulkan can't start, the editor falls back to OpenGL and says why in Logs.");
}

// ---- Graphics settings the editor started with (see GraphicsChangesWaiting) ----
namespace {
struct GraphicsInUse {
    bool set = false;
    GraphicsAPI api = GraphicsAPI::OpenGL;
    int openglVersion = 0, vulkanVersion = 0;
    std::string graphicsCard;
    bool gpuMessages = true, anisotropic = true, shaderCache = true, textureStorage = true;
};
GraphicsInUse g_inUse;
}

void ProjectSettings::MarkGraphicsInUse() const
{
    g_inUse.set = true;
    g_inUse.api = graphicsApi;
    g_inUse.openglVersion = openglVersion;
    g_inUse.vulkanVersion = vulkanVersion;
    g_inUse.graphicsCard = graphicsCard;
    g_inUse.gpuMessages = gpuMessages;
    g_inUse.anisotropic = useAnisotropic;
    g_inUse.shaderCache = useShaderCache;
    g_inUse.textureStorage = useTextureStorage;
}

bool ProjectSettings::GpuMessagesInUse() { return g_inUse.set && g_inUse.gpuMessages; }

std::vector<std::string> ProjectSettings::GraphicsChangesWaiting() const
{
    std::vector<std::string> changed;
    if (!g_inUse.set) return changed;
    if (graphicsApi != g_inUse.api) changed.push_back("Graphics API");
    if (graphicsApi == GraphicsAPI::OpenGL && openglVersion != g_inUse.openglVersion) changed.push_back("OpenGL Version");
    if (graphicsApi == GraphicsAPI::Vulkan && vulkanVersion != g_inUse.vulkanVersion) changed.push_back("Vulkan Version");
    if (graphicsCard != g_inUse.graphicsCard) changed.push_back("Graphics Card");
    if (gpuMessages != g_inUse.gpuMessages) changed.push_back("GPU Messages");
    if (useAnisotropic != g_inUse.anisotropic) changed.push_back("Anisotropic Filtering");
    if (useShaderCache != g_inUse.shaderCache) changed.push_back("Shader Cache");
    if (useTextureStorage != g_inUse.textureStorage) changed.push_back("Fixed-Size Textures");
    return changed;
}

void ProjectSettings::ReflectMemory(Reflector& r)
{
    r.Enum("Destroy Mode", destroyMode, { "Immediate", "End Of Frame (Unity-like)", "Incremental" });
    r.Info("Immediate: freed instantly (fastest, but don't touch a brick after destroying it).\n"
           "End Of Frame: freed after all Updates (safe, like Unity).\n"
           "Incremental: freed a few per frame - no spikes when destroying thousands.");
    r.Field("Incremental Budget", incrementalBudget, Tooltip("Bricks freed per frame in Incremental mode"));
}

void ProjectSettings::ReflectPhysics(Reflector& r)
{
    r.Field("Gravity", gravity);
    r.Field("Fixed Timestep", fixedTimestep, Range(0.001f, 0.1f));
    r.Field("Max Steps Per Frame", maxFixedSteps);
}

void ProjectSettings::ReflectScripting(Reflector& r)
{
    r.Field("Compiler", compiler, Tooltip("C++ compiler used for Assets scripts (GCC: g++)"));
    r.Field("Make Command", makeCommand, Tooltip("Empty = make on Linux, mingw32-make on Windows"));
    r.EnumOf("Configuration", scriptConfig, { "Debug (-O0 -g)", "Release (-O2)" });
    r.Field("Extra Flags", extraFlags);
    r.Field("Auto Recompile", autoRecompile, Tooltip("Recompile when a .cpp/.h in Assets changes"));
    r.Field("Lua Full System Access", luaSystemAccess,
            Tooltip("Off (safer): Lua scripts can read files in the project and save folder and write save files there, "
                    "but can't run programs (os.execute, io.popen), load native libraries or compiled bytecode, or read "
                    "and change files elsewhere.\nOn: Lua can do anything your user account can - only for projects and mods you trust."));
    if (luaSystemAccess)
        r.Info("Lua scripts have full access to this computer. Turn it off unless a script really needs to run programs "
               "or use files outside the project.");
    else
        r.Info("Lua save files go in os.savefolder() (your user folder, per project). Files in the project can be read; "
               "Plugins, tmp, Log, Project.brick and code files can't be changed from Lua.");
}

void ProjectSettings::ReflectLinux(Reflector& r)
{
    r.EnumOf("Display Server", linuxDisplay, { "Wayland (recommended)", "X11" });
    r.Field("Allow X11 Fallback", allowX11Fallback, Tooltip("If no Wayland session is running, use X11/XWayland instead of failing"));
    r.Info("Needs an editor restart.");
}

void ProjectSettings::ReflectWindows(Reflector& r)
{
    r.Field("Scale To Monitor DPI", windowsScaleToMonitor, Tooltip("Bigger window + UI on high-DPI screens. Needs restart."));
    r.Field("Dark Title Bar", windowsDarkTitleBar, Tooltip("Windows 10/11 dark window frame"));
}

void ProjectSettings::ReflectAndroid(Reflector& r)
{
    r.Field("Package Name", androidPackage, Tooltip("The app's id on phones and in Google Play, e.g. com.mycompany.mygame. "
                                                     "Empty: made from Company Name + Product Name. Don't change it once the game is published."));
    r.Field("Version Code", androidVersionCode, Tooltip("A whole number: raise it for every version you publish (Android won't install an older one over a newer one)"));
    r.Field("Version Name", androidVersionName, Tooltip("What players see, e.g. 1.0.2"));
    r.Enum("Orientation", androidOrientation, { "Landscape", "Portrait", "Follow the phone" });
    if (androidVersionCode < 1) androidVersionCode = 1;
    if (r.IsLoading()) return;
    r.Info(("App id: " + AndroidPackage() + ". Android games need Android 11+ with Vulkan, and are built in the Build window "
            "(Target: Android).").c_str());
}

std::string ProjectSettings::AndroidPackage() const
{
    if (!androidPackage.empty()) return androidPackage;
    auto part = [](const std::string& s) {
        std::string out;
        for (char c : s) if (std::isalnum((unsigned char)c) && (unsigned char)c < 128) out += (char)std::tolower((unsigned char)c);
        if (out.empty() || !std::isalpha((unsigned char)out[0])) out = "app" + out;
        return out;
    };
    return "com." + part(companyName) + "." + part(productName);
}

void ProjectSettings::ReflectAll(Reflector& r)
{
    ReflectGeneral(r); ReflectGraphics(r); ReflectMemory(r);
    ReflectPhysics(r); ReflectScripting(r); ReflectLinux(r); ReflectWindows(r); ReflectAndroid(r);
    ReflectQuality(r); ReflectSteam(r);
    if (r.IsLoading() || r.IsSaving()) {          // the Build window's protection choices (it shows them itself)
        r.Field("Launcher", launcherMode);
        r.Field("Launcher Key File", launcherKeyFile);
        r.Field("Sandbox", sandbox);
        r.Field("PC Lock", pcLock);
        r.Field("Delete On Failed Check", deleteOnFail);
        r.Field("Build For Steam", steamBuild);
        if (launcherMode < 0 || launcherMode > 2) launcherMode = 0;
    }
}

void ProjectSettings::ReflectQuality(Reflector& r)
{
    r.Field("Default Points", qualityPoints, FieldOptions{ -2, 10, 1, false, false,
            "Graphics quality for games built without a launcher (and Android games): -2 lowest .. 10 best. "
            "A launcher works it out from each player's hardware on the first start instead." });
    qualityPoints = ClampPoints(qualityPoints);
    if (r.IsLoading() || r.IsSaving()) return;
    QualityLevel q = QualityForPoints(qualityPoints);
    char line[320];
    std::snprintf(line, sizeof(line), "%d points = %s: %d%% resolution, shadows %s, effects %s%s%s%s%s, %s",
                  q.points, QualityPointsName(q.points), (int)(q.renderScale * 100.0f + 0.5f),
                  !q.shadows ? "off" : q.shadowResolution == 2 ? "up to 4096" : q.shadowResolution == 1 ? "up to 2048" : "up to 1024",
                  !q.postProcessing ? "off" : "on (anti-aliasing", q.bloom ? ", bloom" : "", q.motionBlur ? ", motion blur" : "",
                  q.depthOfField ? ", depth of field" : "", !q.postProcessing ? "" : (q.ambientOcclusion ? ", ambient occlusion)" : ")"),
                  q.frameRateLimit ? (std::to_string(q.frameRateLimit) + " fps limit").c_str() : "no fps limit");
    r.Info(line);
    static std::string here;                       // asked once: it reads the OS (and may run nvidia-smi)
    static int herePoints = 0;
    if (here.empty()) { HardwareInfo h = DetectHardware(); here = HardwareSummary(h); herePoints = HardwareScore(h); }
    r.Info(("This PC: " + std::to_string(herePoints) + " points (" + QualityPointsName(herePoints) + ") - " + here).c_str());
    r.Info("Games keep these values in Settings.json in their save folder, where players (and scripts: Quality.SetPoints, "
           "Quality.Set) can change them. Quality only turns things down: effects a scene doesn't use stay off at 10 points.");
}

void ProjectSettings::ReflectSteam(Reflector& r)
{
    r.Field("App ID", steamAppId, Tooltip("Your game's Steam App ID (Steamworks partner site)"));
    r.Field("Steamworks SDK Folder", steamSdkFolder, Tooltip("The sdk folder of the Steamworks SDK you downloaded from partner.steamgames.com "
                                                              "(it has redistributable_bin/ inside). The engine doesn't download it: its license is between you and Valve."));
    if (steamAppId < 0) steamAppId = 0;
    if (r.IsLoading() || r.IsSaving()) return;
    r.Info("Used when Build window > Protection > Build for Steam is on: the launcher checks that the player owns the game "
           "through Steam before starting it, and the Steam API library from the SDK goes next to it.");
}

bool ProjectSettings::Load(const std::string& path)
{
    std::string fText_;   // the game archive first (built games), then the disk
    bool fFound_ = Files::ReadAll(path, fText_);
    std::istringstream f(fText_);
    if (!fFound_) { Log::Warn("No project settings found, using defaults (%s)", path.c_str()); return false; }
    try {
        Json j = Json::parse(f);
        JsonReader reader(j);
        ReflectAll(reader);
        return true;
    } catch (const std::exception& e) {
        Log::Error("ProjectSettings.json is broken: %s", e.what());
        return false;
    }
}

bool ProjectSettings::Save(const std::string& path)
{
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    Json j = Json::object();
    JsonWriter writer(j);
    ReflectAll(writer);
    if (!Files::WriteAtomic(path, j.dump(2))) { Log::Error("Could not save %s", path.c_str()); return false; }
    return true;
}

std::string ProjectSettings::EffectiveMakeCommand() const
{
    return makeCommand.empty() ? Platform::DefaultMakeCommand() : makeCommand;
}

} // namespace BE
