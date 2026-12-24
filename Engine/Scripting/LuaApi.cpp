// LuaApi.cpp - finds Lua 5.4 and fills in the function table (see LuaApi.h).
#define BE_LUA_NO_MACROS
#include "Scripting/LuaApi.h"
#include "Platform/Platform.h"
#include "Core/Log.h"
#include "Core/Files.h"
#include "Project/Project.h"
#include "Project/ProjectSettings.h"
#include <filesystem>
#include <cstring>
#include <cctype>
#include <algorithm>

namespace BE {
namespace LuaApi {

static LuaFunctions g_fns;
static LuaFunctions g_real;     // the Lua library's own functions (g_fns gets safe versions of a few)
static bool        g_tried = false, g_loaded = false;
static std::string g_source, g_error;

LuaFunctions& Fns()            { return g_fns; }
bool IsLoaded()                { return g_loaded; }
const std::string& Source()    { return g_source; }

// Fills every function from one library. False (and names the first missing one) if incomplete.
static bool Resolve(void* lib, std::string& missing)
{
    if (!lib) return false;
    LuaFunctions f;
#define BE_LUA_RESOLVE(ret, name, args) \
    f.name = reinterpret_cast<ret (*) args>(Platform::GetSymbol(lib, #name)); \
    if (!f.name) { missing = #name; return false; }
    BE_LUA_FUNCTIONS(BE_LUA_RESOLVE)
#undef BE_LUA_RESOLVE
    g_fns = f;
    return true;
}

static bool Accept(void* lib, const std::string& source, std::string& why)
{
    std::string missing;
    if (!Resolve(lib, missing)) { why = source + " is missing " + missing; return false; }
    lua_State* L = g_fns.luaL_newstate();
    int version = L ? (int)g_fns.lua_version(L) : 0;
    if (L) g_fns.lua_close(L);
    if (version != LUA_VERSION_NUM) {
        why = source + " is Lua " + std::to_string(version / 100) + "." + std::to_string(version % 100) + ", Brick Engine needs 5.4";
        g_fns = LuaFunctions{};
        return false;
    }
    g_source = source;
    return true;
}

// =============================================================================
//  Script safety
//
//  Lua scripts come with projects, and later with games and mods, so by default they get
//  everything a game needs and nothing more:
//    - files: read inside the project + the save folder; write only the save folder and plain
//      data files in the project (never Plugins/, tmp/, Log/, Project.brick or code files);
//    - no running programs (os.execute, io.popen), native libraries (package.loadlib, C modules),
//      os.exit / os.getenv / os.setlocale, or compiled bytecode (malformed bytecode can corrupt
//      memory - text scripts can't);
//    - debug keeps only traceback / getinfo (the rest can pry into other scripts' internals).
//  Project Settings > Scripting > Lua Full System Access turns all of this off.
//  It's done here, in the engine, so it also covers Plugins copied from older templates.
// =============================================================================
static bool FullAccess() { return ProjectSettings::Get().luaSystemAccess; }

std::string SaveFolder()
{
    std::string name = Project::IsOpen() ? Project::Name() : std::string("Game");
    for (char& c : name) if (!std::isalnum((unsigned char)c) && c != '-' && c != '_' && c != ' ') c = '_';
    return Platform::UserConfigDirectory() + "/Saves/" + name;
}

bool CheckScriptPath(const std::string& path, bool write, std::string& why)
{
    if (FullAccess()) return true;
    if (path.empty() || path.find('\0') != std::string::npos) { why = "empty file name"; return false; }
    std::string saves = SaveFolder();
    if (Files::IsInside(path, saves)) {
        if (write) { std::error_code ec; std::filesystem::create_directories(saves, ec); }
        return true;
    }
    std::string project = Project::IsOpen() ? Project::Directory() : std::filesystem::current_path().generic_string();
    if (!Files::IsInside(path, project)) {
        why = "'" + path + "' is outside the project - Lua scripts can only use files in the project and in os.savefolder() "
              "(Project Settings > Scripting > Lua Full System Access allows more)";
        return false;
    }
    if (!write) return true;
    // writing inside the project: plain data only, never code or the engine's own folders
    std::string rel = Files::Resolve(path).substr(std::min(Files::Resolve(path).size(), Files::Resolve(project).size()));
    while (!rel.empty() && rel[0] == '/') rel.erase(0, 1);
    std::string lower = rel;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    for (const char* folder : { "plugins", "tmp", "log" })
        if (lower == folder || lower.rfind(std::string(folder) + "/", 0) == 0) {
            why = "Lua scripts can't change files in " + std::string(folder) + "/"; return false;
        }
    if (lower == "project.brick") { why = "Lua scripts can't change Project.brick"; return false; }
    size_t dot = lower.find_last_of('.');
    std::string ext = dot == std::string::npos || lower.find('/', dot) != std::string::npos ? "" : lower.substr(dot);
    static const char* code[] = { ".cpp", ".cc", ".cxx", ".c", ".h", ".hpp", ".hh", ".inl", ".mk", ".so", ".dll", ".dylib",
                                  ".exe", ".sh", ".bat", ".cmd", ".ps1", ".desktop", ".lnk", ".brick", ".saving" };
    for (const char* e : code) if (ext == e) { why = "Lua scripts can't write " + ext + " files (code / engine files)"; return false; }
    return true;
}

// check(path, writing) -> true | nil, reason      (for the Lua side below)
static int Lua_CheckPath(lua_State* L)
{
    size_t n = 0;
    const char* p = g_real.lua_tolstring(L, 1, &n);
    std::string why;
    if (!p) why = "a file name (string) is needed";
    else if (CheckScriptPath(std::string(p, n), g_real.lua_toboolean(L, 2) != 0, why)) { g_real.lua_pushboolean(L, 1); return 1; }
    g_real.lua_pushnil(L);
    g_real.lua_pushstring(L, why.c_str());
    return 2;
}

// vfsread(path) -> contents | nil       (the game archive first, then the disk)
static int Lua_VfsRead(lua_State* L)
{
    size_t n = 0;
    const char* p = g_real.lua_tolstring(L, 1, &n);
    std::string text;
    if (!p || !Files::ReadAll(std::string(p, n), text, (size_t)256 << 20)) { g_real.lua_pushnil(L); return 1; }
    g_real.lua_pushlstring(L, text.data(), text.size());
    return 1;
}

static int Lua_SaveFolder(lua_State* L)
{
    std::string dir = SaveFolder();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    g_real.lua_pushstring(L, dir.c_str());
    return 1;
}

static const char* kSafetyScript = R"LUA(
local check, saveFolder, onlyBase, vfsread, fullAccess = ...
local error, type, tostring, select = error, type, tostring, select
local raw_load = load

-- require from the game archive (built games) or the disk: package.path, '?' = module name
local function findModule(name)
  local file = name:gsub("%.", "/")
  local tried = ""
  for template in package.path:gmatch("[^;]+") do
    local path = template:gsub("%?", file)
    if fullAccess or check(path, false) then
      local text = vfsread(path)
      if text then return path, text end
    end
    tried = tried .. "\n\tno file '" .. path .. "'"
  end
  return nil, tried
end
local function moduleSearcher(name)
  local path, text = findModule(name)
  if not path then return text end
  local f, why = raw_load(text, "@" .. path, "t")
  if not f then error("error loading module '" .. name .. "' from file '" .. path .. "':\n\t" .. tostring(why), 2) end
  return f, path
end
if fullAccess then                           -- everything allowed: just let require find archive files too
  if package and package.searchers then table.insert(package.searchers, 2, moduleSearcher) end
  return
end

local function off(what)
  return function() error(what .. " is turned off for Lua scripts (Project Settings > Scripting > Lua Full System Access)", 2) end
end

-- text scripts only: compiled bytecode can be crafted to corrupt memory
load = function(chunk, name, mode, ...) return raw_load(chunk, name, "t", ...) end
loadfile = function(path, mode, ...)
  if path == nil then error("loadfile needs a file name", 2) end
  local ok, why = check(path, false)
  if not ok then return nil, why end
  local text = vfsread(path)                 -- the game archive or the disk
  if not text then return nil, "cannot open " .. tostring(path) end
  if select("#", ...) > 0 then return raw_load(text, "@" .. path, "t", ...) end
  return raw_load(text, "@" .. path, "t")
end
dofile = function(path)
  local f, why = loadfile(path)
  if not f then error(why, 2) end
  return f()
end
if onlyBase then return end

local find = string.find
local function writing(mode) return type(mode) == "string" and (find(mode, "w", 1, true) or find(mode, "a", 1, true) or find(mode, "+", 1, true)) ~= nil end
local io_open, io_lines, io_input, io_output = io.open, io.lines, io.input, io.output
io.open = function(path, mode)
  local ok, why = check(path, writing(mode))
  if not ok then return nil, why end
  return io_open(path, mode)
end
io.lines = function(path, ...)
  if path ~= nil then local ok, why = check(path, false); if not ok then error(why, 2) end end
  return io_lines(path, ...)
end
io.input = function(f)
  if type(f) == "string" then local ok, why = check(f, false); if not ok then error(why, 2) end end
  return io_input(f)
end
io.output = function(f)
  if type(f) == "string" then local ok, why = check(f, true); if not ok then error(why, 2) end end
  return io_output(f)
end
io.popen = off("io.popen (running programs)")

local os_remove, os_rename = os.remove, os.rename
os.remove = function(path)
  local ok, why = check(path, true)
  if not ok then return nil, why end
  return os_remove(path)
end
os.rename = function(from, to)
  local ok, why = check(from, true)
  if ok then ok, why = check(to, true) end
  if not ok then return nil, why end
  return os_rename(from, to)
end
os.execute = off("os.execute (running programs)")
os.exit = off("os.exit")
os.getenv = off("os.getenv")
os.tmpname = off("os.tmpname")
os.setlocale = off("os.setlocale")
os.savefolder = saveFolder

package.loadlib = off("package.loadlib (native libraries)")
package.cpath = ""
package.searchers = { package.searchers[1], moduleSearcher }

local safeDebug = { traceback = debug.traceback, getinfo = debug.getinfo }
debug = safeDebug
package.loaded.debug = safeDebug
)LUA";

static void ApplySafety(lua_State* L, bool onlyBase)
{
    if (g_real.luaL_loadbufferx(L, kSafetyScript, std::strlen(kSafetyScript), "=engine safety", "t") != LUA_OK) {
        Log::Error("Lua safety script: %s", g_real.lua_tolstring(L, -1, nullptr));
        g_real.lua_settop(L, g_real.lua_gettop(L) - 1);
        return;
    }
    g_real.lua_pushcclosure(L, Lua_CheckPath, 0);
    g_real.lua_pushcclosure(L, Lua_SaveFolder, 0);
    g_real.lua_pushboolean(L, onlyBase ? 1 : 0);
    g_real.lua_pushcclosure(L, Lua_VfsRead, 0);
    g_real.lua_pushboolean(L, FullAccess() ? 1 : 0);
    if (g_real.lua_pcallk(L, 5, 0, 0, 0, nullptr) != LUA_OK) {
        Log::Error("Lua safety script: %s", g_real.lua_tolstring(L, -1, nullptr));
        g_real.lua_settop(L, g_real.lua_gettop(L) - 1);
    }
}

// What the Plugins call (through the function table) instead of the library's own versions
static void SafeOpenLibs(lua_State* L)
{
    g_real.luaL_openlibs(L);
    if (!FullAccess() || Files::ArchiveMounted()) ApplySafety(L, false);   // full access: only the archive module finder
}
static int SafeOpenBase(lua_State* L)          // the editor's "props" sandbox opens only base + math/string/table
{
    int results = g_real.luaopen_base(L);
    if (!FullAccess()) ApplySafety(L, true);   // (the base-only part never reaches the full-access branch)
    return results;
}
static int SafeLoadBuffer(lua_State* L, const char* buff, size_t size, const char* name, const char* mode)
{
    return g_real.luaL_loadbufferx(L, buff, size, name, FullAccess() ? mode : "t");
}

static void InstallSafety()
{
    g_real = g_fns;
    g_fns.luaL_openlibs = SafeOpenLibs;
    g_fns.luaopen_base = SafeOpenBase;
    g_fns.luaL_loadbufferx = SafeLoadBuffer;
}

bool Load(std::string* error)
{
    if (!g_tried) {
        g_tried = true;
        std::string why;
        // 1) Lua compiled into the editor (ThirdParty/lua/src present when it was built)
        if (Accept(Platform::OpenProgram(), "Lua built into the editor", why)) g_loaded = true;
        // 2) the system's Lua 5.4 (next to the editor first, then the normal library search)
        std::string notes;
        for (const std::string& name : Platform::LuaLibraryCandidates()) {
            if (g_loaded) break;
            for (const std::string& path : { (std::filesystem::path(Platform::ExecutableDirectory()) / name).string(), name }) {
                std::string err;
                void* lib = Platform::OpenLibrary(path, err, false);
                if (!lib) continue;
                if (Accept(lib, name, why)) { g_loaded = true; break; }
                notes += "\n  " + why;
                Platform::CloseLibrary(lib);
            }
        }
        if (g_loaded) { InstallSafety(); Log::Info("Lua scripting: %s", g_source.c_str()); }
        else g_error = "Lua 5.4 was not found, so Lua Scripts can't run.\n"
                       "  Install it - Arch: sudo pacman -S lua54   Fedora: sudo dnf install lua   "
                       "Ubuntu: sudo apt install liblua5.4-0   Windows: put lua54.dll next to BrickEditor.exe\n"
                       "  (or put the Lua 5.4 source in Gameengine/ThirdParty/lua/src and run make)" + notes;
    }
    if (!g_loaded && error) *error = g_error;
    return g_loaded;
}

} // namespace LuaApi
} // namespace BE
