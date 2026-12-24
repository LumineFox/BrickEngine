#include <cstdlib>
#include "Graphics/Shader.h"
#include "Core/Files.h"
#include "Platform/Platform.h"
#include "Graphics/GL.h"
#include "Core/Log.h"
#include "Graphics/GpuCaps.h"
#include <fstream>
#include <chrono>
#include <filesystem>
#include <cstdint>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace BE {

Shader::~Shader() { if (m_program) glDeleteProgram(m_program); }

static unsigned int CompileStage(GLenum type, const std::string& src, std::string& error)
{
    unsigned int s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        int len = 0;
        glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::string log((size_t)std::max(len, 1), '\0');
        glGetShaderInfoLog(s, len, nullptr, &log[0]);
        error += (type == GL_VERTEX_SHADER ? "[vertex] " : "[fragment] ") + log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

// Replaces  #include "file"  lines with the file's text (searched next to the
// including file, then in Shaders/). Each file is included once per stage
// (vertex / fragment): the "#type" lines start a fresh list.
static bool ExpandIncludes(const std::filesystem::path& file, std::string& out, std::vector<std::string>& seen,
                           std::vector<std::pair<std::string, std::filesystem::file_time_type>>& deps,
                           std::string& error, int depth = 0)
{
    if (depth > 16) { error = "#include nested too deep"; return false; }
    std::string text;
    if (!Files::ReadAll(file.generic_string(), text)) { error = "can't open " + file.generic_string(); return false; }   // archive or disk
    std::istringstream f(text);
    std::string line;
    while (std::getline(f, line)) {
        std::string t = line;
        t.erase(0, t.find_first_not_of(" \t"));
        if (depth == 0 && t.rfind("#type", 0) == 0) seen.clear();       // a new stage needs its own copy
        if (t.rfind("#include", 0) == 0) {
            size_t a = t.find('"'), b = t.find('"', a + 1);
            if (a == std::string::npos || b == std::string::npos) { error = "bad #include line: " + line; return false; }
            std::string name = t.substr(a + 1, b - a - 1);
            std::filesystem::path p = file.parent_path() / name;
            std::error_code ec;
            if (!Files::Exists(p.generic_string())) p = std::filesystem::path("Shaders") / name;
            std::string key = p.lexically_normal().generic_string();
            if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;   // already included
            seen.push_back(key);
            deps.push_back({ key, std::filesystem::last_write_time(p, ec) });
            out += "// ---- begin " + name + " ----\n";
            if (!ExpandIncludes(p, out, seen, deps, error, depth + 1)) return false;
            out += "// ---- end " + name + " ----\n";
            continue;
        }
        out += line + "\n";
    }
    return true;
}

// Inserts "#define X" lines right after the #version line
static std::string AddDefines(const std::string& src, const std::vector<std::string>& defines)
{
    if (defines.empty()) return src;
    std::string block;
    for (const std::string& d : defines) block += "#define " + d + "\n";
    size_t v = src.find("#version");
    if (v == std::string::npos) return block + src;
    size_t eol = src.find('\n', v);
    if (eol == std::string::npos) return src + "\n" + block;
    return src.substr(0, eol + 1) + block + src.substr(eol + 1);
}

// Splits "#type vertex ... #type fragment ..." into two sources.
static bool SplitSource(const std::string& text, std::string& vs, std::string& fs, std::string& error)
{
    std::istringstream in(text);
    std::string line;
    std::string* target = nullptr;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        std::string trimmed = line;
        trimmed.erase(0, trimmed.find_first_not_of(" \t"));
        if (trimmed.rfind("#type", 0) == 0) {
            std::string kind = trimmed.substr(5);
            kind.erase(std::remove_if(kind.begin(), kind.end(), [](unsigned char c) { return std::isspace(c); }), kind.end());
            if (kind == "vertex")        target = &vs;
            else if (kind == "fragment" || kind == "pixel") target = &fs;
            else { error = "Unknown '#type " + kind + "' (use vertex or fragment)"; return false; }
            continue;
        }
        if (target) *target += line + "\n";
    }
    if (vs.empty() || fs.empty()) { error = "Shader needs both '#type vertex' and '#type fragment' sections"; return false; }
    return true;
}

bool Shader::LoadFromFile(const std::string& path, const std::vector<std::string>& defines)
{
    m_path = path;
    m_defines = defines;
    std::error_code ec;
    m_fileTime = std::filesystem::last_write_time(path, ec);
    if (!Files::Exists(path)) { m_lastError = "File not found"; Log::Error("Shader not found: %s", path.c_str()); return false; }

    std::string text, err;
    std::vector<std::string> seen;
    m_includes.clear();
    if (!ExpandIncludes(path, text, seen, m_includes, err)) {
        m_lastError = err;
        Log::Error("Shader %s: %s", path.c_str(), err.c_str());
        return false;
    }
    std::string vs, fs;
    if (!SplitSource(text, vs, fs, err)) {
        m_lastError = err;
        Log::Error("Shader %s: %s", path.c_str(), err.c_str());
        return false;
    }
    std::string name = path;
    for (const std::string& d : defines) name += " [" + d + "]";
    return LoadFromSource(AddDefines(vs, defines), AddDefines(fs, defines), name);
}

// ---- Shader cache (OpenGL 4.1+): compiled programs saved in tmp/ShaderCache ----
static uint64_t Fnv1a(const std::string& s, uint64_t h = 1469598103934665603ull)
{
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    return h;
}

// The cache lives in your user folder, not in the project: compiled shaders go straight to the graphics
// driver, so a project from someone else mustn't be able to bring its own "cached" ones.
// BRICK_CACHE_DIR: set by a game's launcher when it sandboxes the game (it may only write to its save folder)
static std::string CacheFolder()
{
    const char* own = std::getenv("BRICK_CACHE_DIR");
    if (own && *own) return std::string(own) + "/ShaderCache";
    return Platform::UserConfigDirectory() + "/Cache/ShaderCache";
}

static std::string CachePath(const std::string& vs, const std::string& fs)
{
    if (!GpuCaps::Get().shaderCache) return "";
    const GpuCaps& g = GpuCaps::Get();
    uint64_t h = Fnv1a(fs, Fnv1a(vs, Fnv1a(g.renderer + "|" + g.version)));   // a new driver = a new cache
    char name[40];
    snprintf(name, sizeof(name), "%016llx.bin", (unsigned long long)h);
    return CacheFolder() + "/" + std::string(name);
}

static unsigned int LoadCachedProgram(const std::string& path)
{
    if (path.empty()) return 0;
    std::ifstream in(path, std::ios::binary);
    if (!in) return 0;
    uint32_t format = 0;
    in.read((char*)&format, 4);
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!in.eof() && !in.good()) return 0;
    unsigned int prog = glCreateProgram();
    glProgramBinary(prog, format, data.data(), (GLsizei)data.size());
    int ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { glDeleteProgram(prog); std::error_code ec; std::filesystem::remove(path, ec); return 0; }   // stale: rebuild
    std::error_code ec;
    std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec);   // still in use: keep it
    return prog;
}

static void SaveCachedProgram(const std::string& path, unsigned int prog)
{
    if (path.empty()) return;
    int len = 0;
    glGetProgramiv(prog, GL_PROGRAM_BINARY_LENGTH, &len);
    if (len <= 0) return;
    std::string data((size_t)len, '\0');
    GLenum format = 0;
    glGetProgramBinary(prog, len, nullptr, &format, &data[0]);
    uint32_t f = format;
    std::string file((const char*)&f, 4);
    file += data;
    Files::WriteAtomic(path, file, /*private*/ true);
    // once per run: drop cached shaders nobody used for 60 days (edited shaders leave old ones behind)
    static bool pruned = false;
    if (!pruned) {
        pruned = true;
        std::error_code ec;
        auto cutoff = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24 * 60);
        for (auto& e : std::filesystem::directory_iterator(CacheFolder(), ec))
            if (e.path().extension() == ".bin" && e.last_write_time(ec) < cutoff) std::filesystem::remove(e.path(), ec);
    }
}

bool Shader::LoadFromSource(const std::string& vertexSrc, const std::string& fragmentSrc, const std::string& debugName)
{
    std::string cachePath = CachePath(vertexSrc, fragmentSrc);
    if (unsigned int cached = LoadCachedProgram(cachePath)) {
        if (m_program) glDeleteProgram(m_program);
        m_program = cached;
        m_lastError.clear();
        m_locations.clear(); m_locationCount = 0;
        ConnectFrameBlock();
        FindProperties();
        return true;
    }
    std::string err;
    unsigned int vs = CompileStage(GL_VERTEX_SHADER, vertexSrc, err);
    unsigned int fs = CompileStage(GL_FRAGMENT_SHADER, fragmentSrc, err);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        m_lastError = err;
        Log::Error("Shader %s failed to compile:\n%s", debugName.c_str(), err.c_str());
        return false;
    }
    unsigned int prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    if (!cachePath.empty()) glProgramParameteri(prog, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    int ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        int len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log((size_t)std::max(len, 1), '\0');
        glGetProgramInfoLog(prog, len, nullptr, &log[0]);
        glDeleteProgram(prog);
        m_lastError = log;
        Log::Error("Shader %s failed to link:\n%s", debugName.c_str(), log.c_str());
        return false;
    }
    if (m_program) glDeleteProgram(m_program);
    m_program = prog;
    m_lastError.clear();
    m_locations.clear(); m_locationCount = 0;
    SaveCachedProgram(cachePath, prog);
    ConnectFrameBlock();
    FindProperties();
    return true;
}

// Shaders that include Include/BrickFrame.glsl get the camera, lights, fog and shadows
// from one buffer filled once per frame (binding point 0) instead of per object.
void Shader::ConnectFrameBlock()
{
    GLuint block = glGetUniformBlockIndex(m_program, "BrickFrame");
    m_usesFrameBlock = block != GL_INVALID_INDEX;
    if (m_usesFrameBlock) glUniformBlockBinding(m_program, block, 0);
}

void Shader::FindProperties()
{
    m_properties.clear();
    int count = 0;
    glGetProgramiv(m_program, GL_ACTIVE_UNIFORMS, &count);
    for (int i = 0; i < count; ++i) {
        char name[128]; GLsizei len = 0; GLint size = 0; GLenum type = 0;
        glGetActiveUniform(m_program, (GLuint)i, sizeof(name), &len, &size, &type, name);
        std::string n(name, (size_t)len);
        if (n.rfind("be_", 0) == 0 || n.rfind("gl_", 0) == 0 || size != 1) continue;   // engine / arrays
        ShaderProperty p;
        p.name = n;
        if      (type == GL_FLOAT)      p.type = ShaderProperty::Float;
        else if (type == GL_FLOAT_VEC2) p.type = ShaderProperty::Vec2;
        else if (type == GL_FLOAT_VEC3) p.type = ShaderProperty::Vec3;
        else if (type == GL_FLOAT_VEC4) {
            std::string lower = n;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            p.type = lower.find("color") != std::string::npos || lower.find("colour") != std::string::npos
                   ? ShaderProperty::Color : ShaderProperty::Vec4;
        }
        else if (type == GL_SAMPLER_2D) p.type = ShaderProperty::Texture;
        else continue;
        GLint loc = glGetUniformLocation(m_program, name);
        float def[4] = { 0, 0, 0, 0 };
        if (loc >= 0 && p.type != ShaderProperty::Texture) glGetUniformfv(m_program, loc, def);
        p.defaultValue = vec4(def[0], def[1], def[2], def[3]);
        p.location = loc;
        if (p.type == ShaderProperty::Texture) {          // what an empty slot shows, by its name
            std::string lower = n;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            p.defaultTexture = lower.find("normal") != std::string::npos ? ShaderProperty::FlatNormal
                             : lower.find("emiss") != std::string::npos ? ShaderProperty::Black
                             : lower.find("particle") != std::string::npos ? ShaderProperty::SoftParticle
                             : ShaderProperty::White;
        }
        m_properties.push_back(p);
    }
    std::sort(m_properties.begin(), m_properties.end(),
              [](const ShaderProperty& a, const ShaderProperty& b) { return a.name < b.name; });
}

void Shader::Bind() const { glUseProgram(m_program); }

int Shader::Location(const char* name)
{
    uint64_t h = 1469598103934665603ull;                    // FNV-1a
    for (const char* c = name; *c; ++c) { h ^= (unsigned char)*c; h *= 1099511628211ull; }
    if (m_locations.empty()) m_locations.resize(64);
    size_t mask = m_locations.size() - 1;
    for (size_t i = (size_t)h & mask;; i = (i + 1) & mask) {
        LocationSlot& slot = m_locations[i];
        if (!slot.used) break;
        if (slot.hash == h && slot.name == name) return slot.location;
    }
    int loc = m_program ? glGetUniformLocation(m_program, name) : -1;
    if ((m_locationCount + 1) * 2 > m_locations.size()) {   // keep it at most half full
        std::vector<LocationSlot> old = std::move(m_locations);
        m_locations.assign(old.size() * 2, LocationSlot());
        m_locationCount = 0;
        size_t m2 = m_locations.size() - 1;
        for (LocationSlot& o : old) {
            if (!o.used) continue;
            size_t j = (size_t)o.hash & m2;
            while (m_locations[j].used) j = (j + 1) & m2;
            m_locations[j] = std::move(o);
            ++m_locationCount;
        }
    }
    size_t m3 = m_locations.size() - 1;
    size_t j = (size_t)h & m3;
    while (m_locations[j].used) j = (j + 1) & m3;
    m_locations[j].hash = h;
    m_locations[j].name = name;
    m_locations[j].location = loc;
    m_locations[j].used = true;
    ++m_locationCount;
    return loc;
}

bool Shader::HasUniform(const char* name) { return Location(name) >= 0; }
void Shader::SetInt  (const char* n, int v)          { int l = Location(n); if (l >= 0) glUniform1i(l, v); }
void Shader::SetFloat(const char* n, float v)        { int l = Location(n); if (l >= 0) glUniform1f(l, v); }
void Shader::SetVec2 (const char* n, const vec2& v)  { int l = Location(n); if (l >= 0) glUniform2f(l, v.x, v.y); }
void Shader::SetVec3 (const char* n, const vec3& v)  { int l = Location(n); if (l >= 0) glUniform3f(l, v.x, v.y, v.z); }
void Shader::SetVec4 (const char* n, const vec4& v)  { int l = Location(n); if (l >= 0) glUniform4f(l, v.x, v.y, v.z, v.w); }
void Shader::SetMat4 (const char* n, const mat4& m)  { int l = Location(n); if (l >= 0) glUniformMatrix4fv(l, 1, GL_FALSE, glm::value_ptr(m)); }

bool Shader::FileChanged() const
{
    if (m_path.empty()) return false;
    std::error_code ec;
    auto t = std::filesystem::last_write_time(m_path, ec);
    if (!ec && t != m_fileTime) return true;
    for (auto& inc : m_includes) {                 // an #included file changed
        auto ti = std::filesystem::last_write_time(inc.first, ec);
        if (!ec && ti != inc.second) return true;
    }
    return false;
}

bool Shader::Reload()
{
    if (m_path.empty()) return false;
    std::vector<std::string> defines = m_defines;
    bool ok = LoadFromFile(m_path, defines);
    if (ok) Log::Info("Reloaded shader %s", m_path.c_str());
    return ok;
}

} // namespace BE
