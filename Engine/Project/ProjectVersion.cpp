#include "Project/ProjectVersion.h"
#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include "Core/Version.h"
#include "Core/Files.h"
#include "Core/Log.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>

namespace fs = std::filesystem;

namespace BE {
namespace ProjectVersion {

namespace {
    const char* kStampFile = "EngineVersion.json";
    const char* kRequired[] = { "Plugins", "Shaders" };     // engine-provided parts of a project (from the template)

    // The template's required files, as paths relative to the template folder (sorted)
    std::vector<std::string> RequiredFiles(const fs::path& templ)
    {
        std::vector<std::string> files;
        std::error_code ec;
        for (const char* root : kRequired)
            for (auto it = fs::recursive_directory_iterator(templ / root, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                if (ec) break;
                if (it->is_regular_file(ec)) files.push_back(fs::relative(it->path(), templ, ec).generic_string());
            }
        std::sort(files.begin(), files.end());
        return files;
    }

    // FNV-1a over the required files' names and contents: which template a project was updated from
    std::string Fingerprint(const fs::path& templ)
    {
        unsigned long long h = 1469598103934665603ull;
        auto mix = [&h](const std::string& s) { for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; } h ^= 0xFF; h *= 1099511628211ull; };
        for (const std::string& rel : RequiredFiles(templ)) {
            std::string data;
            Files::ReadAll((templ / rel).string(), data);
            mix(rel);
            mix(data);
        }
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%016llx", h);
        return buf;
    }

    std::vector<int> Parts(const std::string& v)
    {
        std::vector<int> p;
        const char* s = v.c_str();
        while (*s) {
            char* end = nullptr;
            long n = std::strtol(s, &end, 10);
            if (end == s) break;
            p.push_back((int)n);
            s = end;
            if (*s == '.') ++s; else break;
        }
        while (p.size() < 3) p.push_back(0);
        return p;
    }
}

const char* EngineVersion() { return BRICK_ENGINE_VERSION; }

int Compare(const std::string& a, const std::string& b)
{
    std::vector<int> x = Parts(a), y = Parts(b);
    for (size_t i = 0; i < std::max(x.size(), y.size()); ++i) {
        int p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p < q ? -1 : 1;
    }
    return 0;
}

Stamp Read(const std::string& projectDir)
{
    Stamp s;
    std::string text;
    if (!Files::ReadAll((fs::path(projectDir) / kStampFile).string(), text)) return s;
    nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return s;
    s.exists = true;
    if (j.contains("engine") && j["engine"].is_string())   s.engine = j["engine"].get<std::string>();
    if (j.contains("template") && j["template"].is_string()) s.templ = j["template"].get<std::string>();
    return s;
}

bool Write(std::string& error, const std::string& projectDir)
{
    nlohmann::json j;
    j["format"] = "BrickEngineVersion";
    j["engine"] = EngineVersion();
    ProjectSettings settings;                // the template the project came from (Project.brick)
    settings.Load((fs::path(projectDir) / "Project.brick").string());
    j["template"] = Fingerprint(Project::TemplateDirectory(settings.templateName));
    j["note"] = "The Brick Engine version that last updated this project's Plugins/ and Shaders/ files. "
                "Opening the project in another version offers to update them.";
    if (!Files::WriteAtomic((fs::path(projectDir) / kStampFile).string(), j.dump(2) + "\n")) {
        error = "can't write " + std::string(kStampFile);
        return false;
    }
    return true;
}

Check Scan()
{
    Check c;
    c.stamp = Read();
    c.templateDir = Project::ProjectTemplateDirectory();
    fs::path templ = c.templateDir;
    std::string print = Fingerprint(templ);
    if (!c.stamp.exists) c.state = State::Older;          // made before version stamps
    else {
        int cmp = Compare(c.stamp.engine, EngineVersion());
        c.state = cmp < 0 ? State::Older : cmp > 0 ? State::Newer
                : (c.stamp.templ == print ? State::Current : State::Older);   // same version, template changed since
    }
    if (c.state == State::Current) return c;
    std::error_code ec;
    for (const std::string& rel : RequiredFiles(templ)) {
        if (!fs::exists(rel, ec)) { c.add.push_back(rel); continue; }
        std::string mine, theirs;
        Files::ReadAll((templ / rel).string(), mine);
        Files::ReadAll(rel, theirs);
        if (mine == theirs) ++c.same;
        else c.overwrite.push_back(rel);
    }
    return c;
}

bool Apply(const Check& c, bool backup, std::string& backupDir, std::string& error)
{
    std::error_code ec;
    fs::path templ = c.templateDir;
    backupDir.clear();
    if (backup && !c.overwrite.empty()) {
        char when[32];
        std::time_t now = std::time(nullptr);
        std::strftime(when, sizeof(when), "%Y%m%d-%H%M%S", std::localtime(&now));
        std::string from = c.stamp.exists && !c.stamp.engine.empty() ? c.stamp.engine : "unknown";
        backupDir = "Backups/Upgrade-" + std::string(when) + "-from-" + from + "-to-" + EngineVersion();
        for (const std::string& rel : c.overwrite) {
            fs::path to = fs::path(backupDir) / rel;
            fs::create_directories(to.parent_path(), ec);
            std::string copyError;
            if (!Files::Copy(rel, to.string(), copyError)) { error = "couldn't back up " + rel + ": " + copyError + " (nothing was changed)"; return false; }
        }
    }
    int done = 0;
    for (const std::vector<std::string>* list : { &c.overwrite, &c.add })
        for (const std::string& rel : *list) {
            fs::create_directories(fs::path(rel).parent_path(), ec);
            std::string data;
            if (!Files::ReadAll((templ / rel).string(), data) || !Files::WriteAtomic(rel, data)) {
                error = "couldn't update " + rel + " (" + std::to_string(done) + " files were updated before it)";
                return false;
            }
            ++done;
        }
    if (!Write(error)) return false;
    Log::Info("Project updated to Brick Engine %s: %d file%s overwritten, %d added%s%s", EngineVersion(),
              (int)c.overwrite.size(), c.overwrite.size() == 1 ? "" : "s", (int)c.add.size(),
              backupDir.empty() ? "" : " - the old files are in ", backupDir.c_str());
    return true;
}

} // namespace ProjectVersion
} // namespace BE
