// Version stamps: every project has EngineVersion.json saying which editor version (and which project template)
// last updated it. Opening a project in another editor version compares the stamp, and scans the engine-provided
// files - the template's Plugins/ and Shaders/ - against the project: which would be overwritten, which added,
// which already match. The user's own files are never touched.
// Works on the open project (the current folder is the project folder).
#pragma once
#include <string>
#include <vector>

namespace BE {
namespace ProjectVersion {

const char* EngineVersion();              // this editor's version (Core/Version.h)

struct Stamp {
    bool exists = false;                  // false: made before version stamps
    std::string engine;                   // e.g. "1.0.0"
    std::string templ;                    // fingerprint of the template it was updated from
};
Stamp Read(const std::string& projectDir = ".");
bool  Write(std::string& error, const std::string& projectDir = ".");   // stamps the project with this editor

// -1: a.b.c older than x.y.z, 0: same, 1: newer
int Compare(const std::string& a, const std::string& b);

enum class State { Current, Older, Newer };
struct Check {
    State state = State::Current;
    Stamp stamp;
    std::vector<std::string> overwrite;   // in both, different contents
    std::vector<std::string> add;         // missing from the project
    int same = 0;                         // already identical
    std::string templateDir;
};
Check Scan();                             // compares the open project with this editor

// Copies this editor's files over (overwrite + add) and stamps the project. backup: the files that get
// overwritten are copied to Backups/Upgrade-<date>/ first (backupDir says where).
bool Apply(const Check& check, bool backup, std::string& backupDir, std::string& error);

} // namespace ProjectVersion
} // namespace BE
