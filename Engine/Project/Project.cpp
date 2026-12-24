#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include "Project/ProjectVersion.h"
#include "Platform/Platform.h"
#include "Core/CrashReport.h"
#include "Core/Watchdog.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include "Core/Files.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <ctime>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <cstdio>

namespace fs = std::filesystem;

namespace BE {
namespace Project {

namespace {
    const char* kDefaultTemplate = "Showcase";
    std::string g_engineDir = ".";
    std::string g_projectDir;
    std::string g_sessionStem;
    bool        g_open = false;
    bool        g_trusted = false;

    std::string RecentFile()  { return Platform::UserConfigDirectory() + "/recent_projects.json"; }
    std::string TrustFile()   { return Platform::UserConfigDirectory() + "/trusted_projects.json"; }

    std::vector<std::string> LoadTrusted(bool& existed)
    {
        std::vector<std::string> out;
        std::ifstream f(TrustFile());
        existed = (bool)f;
        if (!f) return out;
        try {
            Json j = Json::parse(f);
            for (auto& p : j) if (p.is_string()) out.push_back(p.get<std::string>());
        } catch (...) {}
        return out;
    }
    void SaveTrusted(const std::vector<std::string>& list)
    {
        Files::WriteAtomic(TrustFile(), Json(list).dump(2) + "\n", /*private*/ true);
    }

    std::string Timestamp()
    {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H-%M-%S", &tm);
        return buf;
    }

    // Keep the Log folder tidy: only the newest 30 session logs (crash files are kept)
    void PruneOldLogs()
    {
        std::error_code ec;
        std::vector<fs::path> logs;
        for (auto& e : fs::directory_iterator("Log", ec))
            if (e.path().extension() == ".log") logs.push_back(e.path());
        std::sort(logs.begin(), logs.end());   // names start with the date, so this is oldest-first
        while (logs.size() > 30) { fs::remove(logs.front(), ec); logs.erase(logs.begin()); }
    }
}

void SetEngineDirectory(const std::string& dir) { g_engineDir = fs::absolute(dir).lexically_normal().generic_string(); }

namespace {
    // Unpacks a tar archive (ustar: regular files and folders) into dest, keeping its folders
    // (the built-in archive holds Baseplate/..., Showcase/..., VRInteractionLab/...). Refuses anything leaving dest.
    bool UnpackTar(const unsigned char* tar, size_t size, const fs::path& dest, std::string& error)
    {
        std::error_code ec;
        fs::create_directories(dest, ec);
        if (ec) { error = ec.message(); return false; }
        size_t pos = 0;
        while (pos + 512 <= size) {
            const char* h = (const char*)tar + pos;
            if (h[0] == 0) break;                                             // the end blocks
            std::string name(h, strnlen(h, 100)), prefix(h + 345, strnlen(h + 345, 155));
            if (!prefix.empty()) name = prefix + "/" + name;
            unsigned long long len = std::strtoull(std::string(h + 124, strnlen(h + 124, 12)).c_str(), nullptr, 8);
            char type = h[156];
            pos += 512;
            if (len > size - pos) { error = "the built-in templates are damaged"; return false; }
            std::string rel = name;
            while (!rel.empty() && rel.back() == '/') rel.pop_back();
            fs::path out = (dest / rel).lexically_normal();
            bool inside = !rel.empty() && rel.find("..") == std::string::npos && rel[0] != '/' &&
                          out.generic_string().rfind(dest.lexically_normal().generic_string(), 0) == 0;
            if (inside && type == '5') fs::create_directories(out, ec);
            else if (inside && (type == '0' || type == 0)) {
                fs::create_directories(out.parent_path(), ec);
                std::ofstream f(out, std::ios::binary | std::ios::trunc);
                f.write((const char*)tar + pos, (std::streamsize)len);
                if (!f) { error = "can't write " + out.string(); return false; }
            }
            pos += (size_t)((len + 511) / 512 * 512);
        }
        return true;
    }

    // The top folders in the archive: the built-in templates' names
    std::vector<std::string> TarTopFolders(const unsigned char* tar, size_t size)
    {
        std::vector<std::string> out;
        size_t pos = 0;
        while (pos + 512 <= size) {
            const char* h = (const char*)tar + pos;
            if (h[0] == 0) break;
            std::string name(h, strnlen(h, 100)), prefix(h + 345, strnlen(h + 345, 155));
            if (!prefix.empty()) name = prefix + "/" + name;
            unsigned long long len = std::strtoull(std::string(h + 124, strnlen(h + 124, 12)).c_str(), nullptr, 8);
            std::string top = name.substr(0, name.find('/'));
            if (!top.empty() && top != "." && std::find(out.begin(), out.end(), top) == out.end()) out.push_back(top);
            pos += 512 + (size_t)((len + 511) / 512 * 512);
        }
        return out;
    }

    std::string TemplateVersion(const unsigned char* data, size_t size)   // FNV-1a of the archive
    {
        unsigned long long h = 1469598103934665603ull;
        for (size_t i = 0; i < size; ++i) { h ^= data[i]; h *= 1099511628211ull; }
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%016llx", h);
        return buf;
    }

    std::string g_builtInDir;          // where the built-in templates were found / unpacked (once per run)
}

std::string BuiltInTemplatesDirectory()
{
    if (!g_builtInDir.empty()) return g_builtInDir;
    std::error_code ec;
    size_t size = 0;
    const unsigned char* tar = EmbeddedTemplate(size);
    fs::path engineTemplates = (fs::path(g_engineDir) / "Templates").lexically_normal();
    if (size < 1024) return engineTemplates.generic_string();           // not built in (Android): the engine folder's
    std::string version = TemplateVersion(tar, size);
    std::vector<std::string> names = TarTopFolders(tar, size);

    for (fs::path base : { fs::path(Platform::ExecutableDirectory()) / "Templates", fs::path(Platform::UserConfigDirectory()) / "Templates" }) {
        fs::path stamp = base / ".BuiltIn.version";
        std::string have;
        Files::ReadAll(stamp.string(), have);
        bool all = true;
        for (auto& n : names) all = all && fs::is_directory(base / n, ec);
        if (all && have == version) return g_builtInDir = base.lexically_normal().generic_string();
        bool movedAll = true;
        for (auto& n : names) {
            fs::path dir = base / n;
            if (!fs::exists(dir, ec)) continue;
            char when[32];                         // from another version (or edited by hand): keep it, aside
            std::time_t now = std::time(nullptr);
            std::strftime(when, sizeof(when), "%Y%m%d-%H%M%S", std::localtime(&now));
            fs::path old = base / (n + ".old-" + std::string(when));
            fs::rename(dir, old, ec);
            if (ec) { movedAll = false; break; }
            Log::Info("The %s template changed with this editor version - the old one is kept as %s", n.c_str(), old.string().c_str());
        }
        if (!movedAll) continue;                   // can't change this place: try the next one
        std::string err;
        if (UnpackTar(tar, size, base, err) && Files::WriteAtomic(stamp.string(), version)) {
            Log::Info("Project templates unpacked to %s", base.string().c_str());
            return g_builtInDir = base.lexically_normal().generic_string();
        }
        for (auto& n : names) fs::remove_all(base / n, ec);   // not writable here (e.g. installed for all users)
    }
    return engineTemplates.generic_string();
}

bool ReadTemplateInfo(const std::string& folder, TemplateInfo& info)
{
    std::error_code ec;
    fs::path dir = folder;
    if (!fs::is_directory(dir, ec)) return false;
    info.folder = dir.lexically_normal().generic_string();
    if (info.id.empty()) info.id = dir.filename().string();
    if (info.name.empty()) info.name = info.id;
    std::string text;
    if (Files::ReadAll((dir / "Template.json").string(), text)) {
        Json j = Json::parse(text, nullptr, false);
        if (j.is_object()) {
            auto str = [&](const char* key, std::string& out) { if (j.contains(key) && j[key].is_string()) out = j[key].get<std::string>(); };
            str("name", info.name);
            str("description", info.description);
            str("engine", info.engine);
            std::string preview;
            str("preview", preview);
            if (!preview.empty() && preview.find("..") == std::string::npos && fs::exists(dir / preview, ec))
                info.preview = (dir / preview).lexically_normal().generic_string();
            if (j.contains("order") && j["order"].is_number_integer()) info.order = j["order"].get<int>();
            if (j.contains("settings") && j["settings"].is_object()) info.settings = j["settings"].dump();
        }
    } else if (fs::exists(dir / "Project.brick", ec)) {        // a plain project: its Product Name
        ProjectSettings s;
        if (s.Load((dir / "Project.brick").string()) && !s.productName.empty()) info.name = s.productName;
    }
    return true;
}

std::vector<TemplateInfo> BuiltInTemplates()
{
    std::vector<TemplateInfo> out;
    std::error_code ec;
    fs::path base = BuiltInTemplatesDirectory();
    for (auto& e : fs::directory_iterator(base, ec)) {
        if (!e.is_directory(ec)) continue;
        std::string n = e.path().filename().string();
        if (n.empty() || n[0] == '.' || n.find(".old-") != std::string::npos || n == "NewProject") continue;
        if (!fs::exists(e.path() / "Template.json", ec)) continue;        // only real templates
        TemplateInfo t;
        t.builtIn = true;
        if (ReadTemplateInfo(e.path().string(), t)) out.push_back(t);
    }
    std::sort(out.begin(), out.end(), [](const TemplateInfo& a, const TemplateInfo& b) { return a.order != b.order ? a.order < b.order : a.name < b.name; });
    return out;
}

std::string TemplateDirectory(const std::string& id)
{
    fs::path base = BuiltInTemplatesDirectory();
    std::error_code ec;
    if (!id.empty() && id.find_first_of("/\\") == std::string::npos && id.find("..") == std::string::npos &&
        fs::exists(base / id / "Template.json", ec))
        return (base / id).lexically_normal().generic_string();
    return (base / kDefaultTemplate).lexically_normal().generic_string();
}

std::string ProjectTemplateDirectory()
{
    return TemplateDirectory(ProjectSettings::Get().templateName);
}

const std::string& EngineDirectory() { return g_engineDir; }

bool IsProjectFolder(const std::string& dir)
{
    std::error_code ec;
    return fs::exists(fs::path(dir) / "Project.brick", ec);
}

bool Create(const std::string& parentDir, const std::string& name, std::string& outDir, std::string& error,
            const ProjectSettings* chosen, const std::string& templateDir, const std::string& templateName, bool trust)
{
    std::string bad = Files::CheckFileName(name);
    if (!bad.empty()) { error = bad; return false; }

    std::error_code ec;
    fs::path dir = fs::absolute(fs::path(parentDir) / name).lexically_normal();
    if (fs::exists(dir, ec) && !fs::is_empty(dir, ec)) { error = "Folder already exists and isn't empty: " + dir.string(); return false; }

    std::string id = templateName.empty() && chosen ? chosen->templateName : templateName;
    fs::path templ = templateDir.empty() ? fs::path(TemplateDirectory(id)) : fs::path(templateDir);
    if (!fs::exists(templ, ec)) { error = "Project template missing: " + templ.string(); return false; }
    if (templateDir.empty() && (id.empty() || !fs::exists(templ / ".." / id, ec))) id = templ.filename().string();
    TemplateInfo info;
    ReadTemplateInfo(templ.string(), info);

    fs::create_directories(dir, ec);
    std::string copyError;
    if (!Files::CopyFolder(templ.u8string(), dir.u8string(), true, copyError)) { error = "Could not copy the template: " + copyError; return false; }
    // what only describes the template, and what never belongs in a new project
    for (const char* f : { "Template.json", "TemplatePreview.png", "EngineVersion.json", "tmp", "Log", "Builds", "Backups" })
        fs::remove_all(dir / f, ec);
    for (auto it = fs::recursive_directory_iterator(dir, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (it->path().extension() == ".brickkey") { fs::remove(it->path(), ec); }
    }
    fs::create_directories(dir / "Log", ec);
    fs::create_directories(dir / "tmp", ec);

    // Settings: the template's own Project.brick if it has one (a template made from a project), else the launcher's;
    // then whatever the template's Template.json says it needs ("settings", in Project.brick's format) on top.
    ProjectSettings settings;
    bool own = fs::exists(dir / "Project.brick", ec);
    std::string templateProduct;
    if (own) { settings.Load((dir / "Project.brick").string()); templateProduct = settings.productName; }
    else if (chosen) settings = *chosen;
    if (settings.productName.empty() || settings.productName == ProjectSettings().productName || settings.productName == templateProduct)
        settings.productName = name;
    if (own) settings.androidPackage.clear();                 // a new game, not the template's app id
    settings.templateName = id;
    std::string brick = (dir / "Project.brick").string();
    settings.Save(brick);
    if (!info.settings.empty()) {
        std::string text;
        Files::ReadAll(brick, text);
        Json j = Json::parse(text, nullptr, false), patch = Json::parse(info.settings, nullptr, false);
        if (j.is_object() && patch.is_object()) {
            j.merge_patch(patch);
            Files::WriteAtomic(brick, j.dump(2));
            ProjectSettings again;                             // and back through the reader, so it's tidy
            again.Load(brick);
            again.Save(brick);
        }
    }
    std::string stampError;
    if (!ProjectVersion::Write(stampError, dir.string()))       // made by this editor version
        Log::Warn("Version stamp: %s", stampError.c_str());

    outDir = dir.generic_string();
    if (trust) Trust(outDir);              // made here from one of the engine's own templates
    Log::Info("Created project %s from the %s template", outDir.c_str(), info.name.c_str());
    return true;
}

bool Open(const std::string& dirIn, std::string& error)
{
    std::error_code ec;
    fs::path dir = fs::absolute(dirIn, ec).lexically_normal();
    if (!IsProjectFolder(dir.string())) { error = "Not a project (no Project.brick): " + dir.string(); return false; }

    fs::current_path(dir, ec);
    if (ec) { error = "Can't enter folder: " + ec.message(); return false; }
    fs::create_directories("Log", ec);
    fs::create_directories("tmp", ec);
    fs::create_directories("Assets", ec);
    fs::create_directories("Plugins", ec);
    fs::create_directories("Shaders", ec);

    g_projectDir = dir.generic_string();
    g_open = true;
    g_trusted = IsTrusted(g_projectDir);   // before AddRecent: the first-run list is "opened before"

    // Session log + crash reporting
    PruneOldLogs();
    g_sessionStem = "Log/Editor_" + Timestamp();
    Log::OpenFile(g_sessionStem + ".log");
    CrashReport::Install(g_sessionStem);
    Watchdog::Start(g_sessionStem, 12.0);              // (the editor: a big import may take a few seconds)

    ProjectSettings::Get() = ProjectSettings();
    ProjectSettings::Get().Load("Project.brick");

    Log::Info("Opened project %s", g_projectDir.c_str());
    Log::Info("Engine: %s | Platform: %s", g_engineDir.c_str(), Platform::Name());
    AddRecent(g_projectDir);
    return true;
}

bool OpenGame(const std::string& gameName, std::string& error)
{
    std::string name = gameName.empty() ? std::string("Game") : gameName;
    for (char& c : name) if (!std::isalnum((unsigned char)c) && c != '-' && c != '_' && c != ' ') c = '_';
    fs::path dir = fs::path(Platform::UserConfigDirectory()) / "Saves" / name;
    std::error_code ec;
    fs::create_directories(dir / "Log", ec);
    fs::current_path(dir, ec);
    if (ec) { error = "Can't use the save folder " + dir.string() + ": " + ec.message(); return false; }
    g_projectDir = dir.generic_string();
    g_open = true;
    g_trusted = true;
    PruneOldLogs();
    g_sessionStem = "Log/Game_" + Timestamp();
    Log::OpenFile(g_sessionStem + ".log");
    CrashReport::Install(g_sessionStem, false);        // no gdb, no memory dump: the game closes at once instead of hanging
    Watchdog::Start(g_sessionStem, 6.0);
    Log::Info("Game: %s | save folder %s | Platform: %s", gameName.c_str(), g_projectDir.c_str(), Platform::Name());
    return true;
}

bool               IsOpen()        { return g_open; }
const std::string& Directory()     { return g_projectDir; }
std::string        Name()          { return fs::path(g_projectDir).filename().string(); }

bool IsTrusted(const std::string& dir)
{
    bool existed = false;
    std::vector<std::string> list = LoadTrusted(existed);
    if (!existed) {
        // First run with trust checks: every project already opened on this PC counts as trusted
        for (const std::string& r : RecentProjects()) list.push_back(Files::Resolve(r));
        SaveTrusted(list);
    }
    std::string me = Files::Resolve(dir);
    return !me.empty() && std::find(list.begin(), list.end(), me) != list.end();
}

void Trust(const std::string& dir)
{
    bool existed = false;
    std::vector<std::string> list = LoadTrusted(existed);
    std::string me = Files::Resolve(dir);
    if (me.empty() || std::find(list.begin(), list.end(), me) != list.end()) return;
    list.push_back(me);
    SaveTrusted(list);
}

bool Trusted() { return g_trusted; }
void TrustCurrent() { if (g_open) { Trust(g_projectDir); g_trusted = true; } }

std::vector<std::string> RecentProjects()
{
    std::vector<std::string> out;
    std::ifstream f(RecentFile());
    if (!f) return out;
    try {
        Json j = Json::parse(f);
        for (auto& p : j) if (p.is_string()) out.push_back(p.get<std::string>());
    } catch (...) {}
    return out;
}

static void SaveRecent(const std::vector<std::string>& list)
{
    std::error_code ec;
    fs::create_directories(Platform::UserConfigDirectory(), ec);
    Files::WriteAtomic(RecentFile(), Json(list).dump(2) + "\n");
}

void AddRecent(const std::string& dir)
{
    auto list = RecentProjects();
    list.erase(std::remove(list.begin(), list.end(), dir), list.end());
    list.insert(list.begin(), dir);
    if (list.size() > 10) list.resize(10);
    SaveRecent(list);
}

void RemoveRecent(const std::string& dir)
{
    auto list = RecentProjects();
    list.erase(std::remove(list.begin(), list.end(), dir), list.end());
    SaveRecent(list);
}

} // namespace Project
} // namespace BE
