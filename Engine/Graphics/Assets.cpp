#include "Graphics/Assets.h"
#include "Core/Log.h"
#include "Graphics/FbxLoader.h"
#include "Graphics/ImportSettings.h"
#include <filesystem>
#include <unordered_map>
#include <memory>
#include <cctype>

namespace BE {

namespace {
    std::unordered_map<std::string, std::unique_ptr<Shader>> g_shaders;
    std::unordered_map<std::string, std::unique_ptr<Mesh>>   g_meshes;
    std::unordered_map<std::string, std::pair<std::filesystem::file_time_type, std::filesystem::file_time_type>> g_meshTimes;   // file, .meta
    std::unordered_map<std::string, bool>                    g_failedMeshes;
    std::unordered_map<std::string, std::unique_ptr<SkinmeshFoundation>> g_foundations;
    std::unordered_map<std::string, std::unique_ptr<Texture>> g_textures;
    std::unordered_map<std::string, bool>                    g_failedTextures;
    std::unordered_map<std::string, std::unique_ptr<StreamTexture>> g_streams;
    std::unordered_map<std::string, bool>                    g_failedStreams;
    std::unordered_map<std::string, bool>                    g_failedFoundations;
    std::unique_ptr<Shader>                                  g_error;
    uint64_t                                                 g_generation = 1;

    // Bright magenta = "this shader is broken", same idea as Unity.
    const char* kErrorVS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 be_Model, be_View, be_Projection;
void main() { gl_Position = be_Projection * be_View * be_Model * vec4(aPos, 1.0); }
)";
    const char* kErrorFS = R"(#version 330 core
out vec4 FragColor;
void main() { FragColor = vec4(1.0, 0.0, 1.0, 1.0); }
)";
}

Shader* Assets::ErrorShader()
{
    if (!g_error) {
        g_error = std::make_unique<Shader>();
        g_error->LoadFromSource(kErrorVS, kErrorFS, "ErrorShader");
    }
    return g_error.get();
}

Shader* Assets::GetShader(const std::string& pathIn, bool skinned)
{
    const std::string path = pathIn.empty() ? std::string(DefaultShader) : pathIn;
    const std::string key = skinned ? path + "|skinned" : path;
    auto it = g_shaders.find(key);
    if (it == g_shaders.end()) {
        auto s = std::make_unique<Shader>();
        std::vector<std::string> defines;
        if (skinned) defines.push_back("BE_SKINNED");
        s->LoadFromFile(path, defines);   // keeps the path even on failure, so saving a fix reloads it
        it = g_shaders.emplace(key, std::move(s)).first;
    }
    return it->second->IsValid() ? it->second.get() : ErrorShader();
}

Texture* Assets::GetTexture(const std::string& path)
{
    if (path.empty()) return nullptr;
    auto it = g_textures.find(path);
    if (it != g_textures.end()) return it->second.get();
    if (g_failedTextures.count(path)) return nullptr;
    auto t = std::make_unique<Texture>();
    if (!t->Load(path)) { g_failedTextures[path] = true; return nullptr; }
    Texture* raw = t.get();
    g_textures[path] = std::move(t);
    return raw;
}

Mesh* Assets::GetMesh(const std::string& path)
{
    if (path.empty()) return nullptr;
    auto it = g_meshes.find(path);
    if (it != g_meshes.end()) return it->second.get();
    if (g_failedMeshes.count(path)) return nullptr;   // don't retry (and spam the log) every frame

    Mesh* m = nullptr;
    if      (path == "builtin:Cube")     m = Mesh::CreateCube();
    else if (path == "builtin:Sphere")   m = Mesh::CreateSphere();
    else if (path == "builtin:Plane")    m = Mesh::CreatePlane();
    else if (path == "builtin:Cylinder") m = Mesh::CreateCylinder();
    else {
        std::string ext = std::filesystem::path(path).extension().string();
        for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
        m = ext == ".fbx" ? Fbx::LoadStatic(path) : Mesh::LoadOBJ(path);
    }
    if (!m) { g_failedMeshes[path] = true; return nullptr; }

    // Import settings (<model>.meta): scale, up axis, flip faces
    if (path.rfind("builtin:", 0) != 0) {
        ModelImport imp = AssetMeta::Load<ModelImport>(path);
        if (imp.scale != 1.0f || imp.upAxis == 1 || imp.flipWinding) {
            std::vector<Vertex> v = m->vertices;
            std::vector<uint32_t> idx = m->indices;
            for (Vertex& x : v) {
                if (imp.upAxis == 1) { x.position = vec3(x.position.x, x.position.z, -x.position.y); x.normal = vec3(x.normal.x, x.normal.z, -x.normal.y); }
                x.position *= imp.scale;
                if (imp.flipWinding) x.normal = -x.normal;
            }
            if (imp.flipWinding) for (size_t i = 0; i + 2 < idx.size(); i += 3) std::swap(idx[i + 1], idx[i + 2]);
            m->Upload(v, idx);
        }
        std::error_code ec;
        g_meshTimes[path] = { std::filesystem::last_write_time(path, ec), AssetMeta::Time(path) };
    }
    g_meshes[path].reset(m);
    return m;
}

SkinmeshFoundation* Assets::GetFoundation(const std::string& path)
{
    if (path.empty()) return nullptr;
    auto it = g_foundations.find(path);
    if (it != g_foundations.end()) return it->second.get();
    if (g_failedFoundations.count(path)) return nullptr;
    auto f = std::make_unique<SkinmeshFoundation>();
    if (!f->Load(path)) { g_failedFoundations[path] = true; return nullptr; }
    SkinmeshFoundation* raw = f.get();
    g_foundations[path] = std::move(f);
    return raw;
}

bool Assets::IsStreamTexture(const std::string& path)
{
    return path.size() > 5 && path.compare(path.size() - 5, 5, ".stex") == 0;
}

StreamTexture* Assets::GetStreamTexture(const std::string& path)
{
    if (path.empty()) return nullptr;
    auto it = g_streams.find(path);
    if (it != g_streams.end()) return it->second.get();
    if (g_failedStreams.count(path)) return nullptr;
    auto st = std::make_unique<StreamTexture>();
    if (!st->Load(path)) { g_failedStreams[path] = true; return nullptr; }
    StreamTexture* raw = st.get();
    g_streams[path] = std::move(st);
    return raw;
}

bool Assets::BindTexture(const std::string& path, int unit)
{
    if (IsStreamTexture(path)) {
        if (StreamTexture* st = GetStreamTexture(path)) { st->Bind(unit); return true; }
        return false;
    }
    if (Texture* t = GetTexture(path)) { t->Bind(unit); return true; }
    return false;
}

unsigned int Assets::TextureId(const std::string& path)
{
    if (IsStreamTexture(path)) { StreamTexture* st = GetStreamTexture(path); return st ? st->ColorTexture() : 0; }
    Texture* t = GetTexture(path);
    return t ? t->Id() : 0;
}

uint64_t Assets::Generation() { return g_generation; }

void Assets::Reload(const std::string& path)
{
    ++g_generation;
    g_meshes.erase(path);
    g_failedMeshes.erase(path);
    auto t = g_textures.find(path);
    if (t != g_textures.end()) t->second->Reload();
    g_failedTextures.erase(path);
    auto f = g_foundations.find(path);
    if (f != g_foundations.end()) f->second->Reload();
    auto s = g_streams.find(path);
    if (s != g_streams.end()) s->second->ReloadSettings();   // new size / frame rate, same textures
    g_failedStreams.erase(path);
}

void Assets::CheckForChanges()
{
    // models whose file or import settings changed are loaded again on next use
    for (auto it = g_meshTimes.begin(); it != g_meshTimes.end();) {
        std::error_code ec;
        auto ft = std::filesystem::last_write_time(it->first, ec);
        if ((!ec && ft != it->second.first) || AssetMeta::Time(it->first) != it->second.second) {
            Log::Info("Reloading %s", it->first.c_str());
            ++g_generation;
            g_meshes.erase(it->first);
            it = g_meshTimes.erase(it);
        } else ++it;
    }
    for (auto& kv : g_shaders)
        if (kv.second->FileChanged()) { kv.second->Reload(); ++g_generation; }   // (a fixed shader replaces the error shader)
    for (auto& kv : g_foundations)
        if (kv.second->FileChanged()) { Log::Info("Reloading %s", kv.first.c_str()); kv.second->Reload(); }
    for (auto& kv : g_textures)
        if (kv.second->FileChanged()) kv.second->Reload();   // repaint a texture, see it update
    for (auto& kv : g_streams)
        if (kv.second->FileChanged()) kv.second->ReloadSettings();   // .stex edited in a text editor
    g_failedTextures.clear();
    g_failedStreams.clear();
    g_failedMeshes.clear();        // allow retrying files that were missing / broken
    g_failedFoundations.clear();
}

void Assets::Shutdown()
{
    ++g_generation;
    g_shaders.clear();
    g_meshes.clear();
    g_meshTimes.clear();
    g_foundations.clear();
    g_textures.clear();
    g_streams.clear();
    Texture::ShutdownDefaults();
    g_error.reset();
}

} // namespace BE
