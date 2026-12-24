#include "Templates.h"
#include "Zip.h"
#include "Project/ProjectSettings.h"
#include "Project/ProjectVersion.h"
#include "Platform/Platform.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <algorithm>
#include <cctype>

namespace fs = std::filesystem;

namespace BE {
namespace Templates {

namespace {
    std::string CacheDirectory() { return Platform::UserConfigDirectory() + "/Cache/Templates"; }

    // A template zip holds the project at its root, or inside one top folder (zipping a folder by hand does that).
    // Returns that folder's prefix ("" or "MyGame/"), or false if it doesn't look like a project.
    bool ProjectPrefix(const std::vector<std::string>& names, std::string& prefix)
    {
        size_t best = std::string::npos;
        for (const std::string& n : names) {
            for (const char* marker : { "Template.json", "Project.brick" }) {
                size_t len = std::char_traits<char>::length(marker);
                if (n.size() < len || n.compare(n.size() - len, len, marker) != 0) continue;
                std::string pre = n.substr(0, n.size() - len);
                if (!pre.empty() && pre.back() != '/') continue;
                if (std::count(pre.begin(), pre.end(), '/') > 1) continue;              // at most one folder deep
                if (best == std::string::npos || pre.size() < best) { best = pre.size(); prefix = pre; }
            }
        }
        if (best != std::string::npos) return true;
        for (const std::string& n : names) {                                          // a project without either
            size_t slash = n.find('/');
            std::string top = slash == std::string::npos ? "" : n.substr(0, slash + 1);
            std::string rest = n.substr(top.size());
            if (rest.rfind("Assets/", 0) == 0 || rest.rfind("Plugins/", 0) == 0) { prefix = top; return true; }
        }
        return false;
    }

    std::string SafeStem(const std::string& s)
    {
        std::string out;
        for (char c : s) out += (std::isalnum((unsigned char)c) || c == '-' || c == '_' || c == ' ' || c == '.') ? c : '_';
        while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
        return out.empty() ? std::string("Template") : out;
    }

    void ReadZipInfo(const std::string& zipPath, Template& t)
    {
        std::vector<std::string> names = Zip::List(zipPath);
        std::string prefix;
        t.info.id = fs::path(zipPath).stem().string();
        t.info.name = t.info.id;
        if (names.empty() || !ProjectPrefix(names, prefix)) { t.usable = false; t.info.description = "This zip doesn't look like a Brick Engine project."; return; }
        t.ownSettings = std::find(names.begin(), names.end(), prefix + "Project.brick") != names.end();
        std::string text;
        if (Zip::ReadFile(zipPath, prefix + "Template.json", text, 1 << 20)) {
            nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
            if (j.is_object()) {
                auto str = [&](const char* key, std::string& out) { if (j.contains(key) && j[key].is_string()) out = j[key].get<std::string>(); };
                str("name", t.info.name);
                str("description", t.info.description);
                str("engine", t.info.engine);
                std::string preview;
                str("preview", preview);
                if (!preview.empty() && preview.find("..") == std::string::npos) {
                    // the picture, unpacked once into the cache (keyed by the zip's size and time, so a new zip refreshes it)
                    std::error_code ec;
                    auto stamp = (long long)fs::file_size(zipPath, ec) ^ (long long)fs::last_write_time(zipPath, ec).time_since_epoch().count();
                    fs::path pic = fs::path(CacheDirectory()) / "Previews" / (SafeStem(t.info.id) + "-" + std::to_string(stamp & 0x7FFFFFFF) + ".png");
                    if (!fs::exists(pic, ec)) {
                        std::string png;
                        if (Zip::ReadFile(zipPath, prefix + preview, png, 8u << 20)) {
                            fs::create_directories(pic.parent_path(), ec);
                            Files::WriteAtomic(pic.string(), png);
                        }
                    }
                    if (fs::exists(pic, ec)) t.info.preview = pic.generic_string();
                }
            }
        } else if (Zip::ReadFile(zipPath, prefix + "Project.brick", text, 1 << 20)) {
            nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
            if (j.is_object() && j.contains("Product Name") && j["Product Name"].is_string() && !j["Product Name"].get<std::string>().empty())
                t.info.name = j["Product Name"].get<std::string>();
        }
        std::string stampText;
        if (t.info.engine.empty() && Zip::ReadFile(zipPath, prefix + "EngineVersion.json", stampText, 1 << 16)) {
            nlohmann::json j = nlohmann::json::parse(stampText, nullptr, false);
            if (j.is_object() && j.contains("engine") && j["engine"].is_string()) t.info.engine = j["engine"].get<std::string>();
        }
        if (t.info.description.empty()) t.info.description = "Your template (" + fs::path(zipPath).filename().string() + ")";
    }
}

std::string UserDirectory()
{
    std::string dir = Platform::UserConfigDirectory() + "/Templates";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

std::vector<Template> All()
{
    std::vector<Template> out;
    for (const Project::TemplateInfo& i : Project::BuiltInTemplates()) {
        Template t;
        t.info = i;
        std::error_code e1;
        t.ownSettings = fs::exists(fs::path(i.folder) / "Project.brick", e1);
        t.newerEngine = !i.engine.empty() && ProjectVersion::Compare(i.engine, ProjectVersion::EngineVersion()) > 0;
        out.push_back(t);
    }
    std::vector<Template> user;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(UserDirectory(), ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::string ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (ext != ".zip") continue;
        Template t;
        t.zip = e.path().generic_string();
        ReadZipInfo(t.zip, t);
        t.info.builtIn = false;
        t.newerEngine = !t.info.engine.empty() && ProjectVersion::Compare(t.info.engine, ProjectVersion::EngineVersion()) > 0;
        user.push_back(t);
    }
    std::sort(user.begin(), user.end(), [](const Template& a, const Template& b) { return a.info.name < b.info.name; });
    out.insert(out.end(), user.begin(), user.end());
    return out;
}

bool Prepare(const Template& t, std::string& folder, std::string& error)
{
    if (t.zip.empty()) {
        folder = t.info.folder;
        if (folder.empty()) { error = "the template's folder is missing"; return false; }
        return true;
    }
    std::vector<std::string> names = Zip::List(t.zip);
    std::string prefix;
    if (names.empty()) { error = fs::path(t.zip).filename().string() + " isn't a zip file (or is damaged)"; return false; }
    if (!ProjectPrefix(names, prefix)) { error = fs::path(t.zip).filename().string() + " doesn't hold a Brick Engine project"; return false; }
    std::error_code ec;
    fs::path dir = fs::path(CacheDirectory()) / "Unpacked" / SafeStem(t.info.id);
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    if (!Zip::Extract(t.zip, dir.string(), error)) { error = "couldn't unpack the template: " + error; return false; }
    fs::path root = dir / prefix;
    if (!fs::is_directory(root, ec)) { error = "the template's project folder is missing after unpacking"; return false; }
    folder = root.lexically_normal().generic_string();
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    return true;
}

bool Add(const std::string& zipPath, std::string& added, std::string& error)
{
    std::vector<std::string> names = Zip::List(zipPath);
    std::string prefix;
    if (names.empty()) { error = "that isn't a zip file (or it's damaged)"; return false; }
    if (!ProjectPrefix(names, prefix)) { error = "that zip doesn't hold a Brick Engine project (no Project.brick, Template.json, Assets/ or Plugins/)"; return false; }
    std::error_code ec;
    fs::path dir = UserDirectory();
    std::string stem = SafeStem(fs::path(zipPath).stem().string());
    fs::path to = dir / (stem + ".zip");
    if (fs::equivalent(zipPath, to, ec)) { added = to.generic_string(); return true; }   // already there
    for (int n = 2; fs::exists(to, ec); ++n) to = dir / (stem + " (" + std::to_string(n) + ").zip");
    std::string copyError;
    if (!Files::Copy(zipPath, to.string(), copyError)) { error = "couldn't copy it into " + dir.string() + ": " + copyError; return false; }
    added = to.generic_string();
    Log::Info("Template added: %s", added.c_str());
    return true;
}

bool Remove(const Template& t, std::string& error)
{
    if (t.zip.empty()) { error = "built-in templates can't be removed"; return false; }
    std::error_code ec;
    fs::remove(t.zip, ec);
    if (ec) { error = ec.message(); return false; }
    Log::Info("Template removed: %s", t.zip.c_str());
    return true;
}

bool LeftOutOfTemplate(const std::string& rel)
{
    std::string top = rel.substr(0, rel.find('/'));
    for (const char* dir : { "tmp", "Builds", "Log", "Backups", ".git" }) if (top == dir) return true;
    std::string ext = fs::path(rel).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (ext == ".brickkey" || ext == ".keystore" || ext == ".jks" || ext == ".p12" || ext == ".pk8") return true;   // keys stay private
    if (rel == "Template.json" || rel == "imgui.ini") return true;                                                  // written fresh
    return false;
}

bool SaveProject(const std::string& projectDir, const std::string& zipPath, const std::string& name,
                 const std::string& description, std::string& error)
{
    std::error_code ec;
    if (!fs::exists(fs::path(projectDir) / "Project.brick", ec)) { error = "no project is open"; return false; }
    nlohmann::json j;
    j["name"] = name;
    j["description"] = description;
    j["engine"] = ProjectVersion::EngineVersion();
    if (fs::exists(fs::path(projectDir) / "TemplatePreview.png", ec)) j["preview"] = "TemplatePreview.png";
    fs::path zip = fs::absolute(zipPath, ec);
    fs::path proj = fs::absolute(projectDir, ec);
    // a zip saved inside the project itself must not end up in its own copy
    auto skip = [&](const std::string& rel) {
        if (LeftOutOfTemplate(rel)) return true;
        std::error_code e2;
        return rel.back() != '/' && fs::equivalent(proj / rel, zip, e2);
    };
    std::string root = SafeStem(name);
    if (!Zip::WriteFolder(proj.string(), root, zip.string(), error, skip, { { "Template.json", j.dump(2) + "\n" } })) return false;
    Log::Info("Saved the project as a template: %s", zip.string().c_str());
    return true;
}

} // namespace Templates
} // namespace BE
