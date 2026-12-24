#include "Graphics/SkinmeshFoundation.h"
#include "Core/Files.h"
#include "Graphics/FbxLoader.h"
#include "Graphics/Mesh.h"
#include "Graphics/GL.h"
#include "Core/JsonReflect.h"
#include "Core/Log.h"
#include <sstream>
#include <fstream>

namespace fs = std::filesystem;

namespace BE {

SkinmeshFoundation::~SkinmeshFoundation()
{
    if (m_ebo) glDeleteBuffers(1, &m_ebo);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
}

static uint64_t HashStructure(const std::vector<FoundationBone>& bones)
{
    uint64_t h = 1469598103934665603ull;            // FNV-1a
    auto mix = [&](unsigned char c) { h ^= c; h *= 1099511628211ull; };
    for (const FoundationBone& b : bones) {
        for (char c : b.name) mix((unsigned char)c);
        mix(0);
        for (int i = 0; i < 4; ++i) mix((unsigned char)(((uint32_t)b.parent >> (8 * i)) & 0xFF));
    }
    return h;
}

bool SkinmeshFoundation::Load(const std::string& sfPath)
{
    path = fs::path(sfPath).generic_string();
    std::error_code ec;
    m_sfTime = fs::last_write_time(path, ec);

    // ---- 1. read the .sf ----
    std::string fText_;   // the game archive first (built games), then the disk
    bool fFound_ = Files::ReadAll(path, fText_);
    std::istringstream f(fText_);
    if (!fFound_) { lastError = "file not found"; Log::Error("Skinmesh Foundation not found: %s", path.c_str()); return false; }
    Json j;
    try { j = Json::parse(f); }
    catch (const std::exception& e) { lastError = e.what(); Log::Error("%s is not valid JSON: %s", path.c_str(), e.what()); return false; }

    modelPath   = j.value("model", std::string());
    importScale = j.value("importScale", 1.0f);
    maxWeights  = j.value("maxWeightsPerVertex", 4);
    if (modelPath.empty()) { lastError = "no \"model\" set"; Log::Error("%s: set \"model\" to an .fbx file", path.c_str()); return false; }
    // a path without a folder is relative to the .sf file itself
    if (modelPath.find('/') == std::string::npos && modelPath.find('\\') == std::string::npos)
        modelPath = (fs::path(path).parent_path() / modelPath).generic_string();
    m_modelTime = fs::last_write_time(modelPath, ec);

    // ---- 2. interpret the skin mesh file ----
    Fbx::SkinData data;
    std::string err;
    if (!Fbx::LoadSkinned(modelPath, maxWeights, data, err)) {
        lastError = err;
        Log::Error("%s: could not read %s (%s)", path.c_str(), modelPath.c_str(), err.c_str());
        return false;
    }
    bones    = std::move(data.bones);
    joints   = std::move(data.joints);
    vertices = std::move(data.vertices);
    indices  = std::move(data.indices);
    structureHash = HashStructure(bones);
    lastError.clear();
    Upload();
    Log::Info("Skinmesh Foundation %s: %zu bones, %zu joints, %zu triangles (from %s)",
              path.c_str(), bones.size(), joints.size(), indices.size() / 3, modelPath.c_str());
    return true;
}

void SkinmeshFoundation::RestModelMatrices(std::vector<mat4>& out) const
{
    out.resize(bones.size());
    for (size_t i = 0; i < bones.size(); ++i) {
        const FoundationBone& b = bones[i];
        mat4 local = glm::translate(mat4(1.0f), b.position) * glm::toMat4(b.rotation) * glm::scale(mat4(1.0f), b.scale);
        out[i] = b.parent >= 0 ? out[(size_t)b.parent] * local : local;
    }
}

void SkinmeshFoundation::Upload()
{
    if (!m_vao) { glGenVertexArrays(1, &m_vao); glGenBuffers(1, &m_vbo); glGenBuffers(1, &m_ebo); }
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(vertices.size() * sizeof(SkinVertex)), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(indices.size() * sizeof(uint32_t)), indices.data(), GL_STATIC_DRAW);
    // layout: 0 position, 1 normal, 2 uv, 3 joints, 4 weights
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, position));
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, normal));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, uv));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, joints));
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, weights));
    glBindVertexArray(0);

    // Rest-pose copy on the CPU (picking + bounds)
    std::vector<mat4> model;
    RestModelMatrices(model);
    std::vector<mat4> jointMats(joints.size());
    for (size_t i = 0; i < joints.size(); ++i)
        jointMats[i] = (joints[i].bone >= 0 ? model[(size_t)joints[i].bone] : mat4(1.0f)) * joints[i].inverseBind;
    std::vector<Vertex> rest(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        const SkinVertex& v = vertices[i];
        mat4 skin(0.0f);
        float total = v.weights.x + v.weights.y + v.weights.z + v.weights.w;
        if (total < 1e-4f) skin = mat4(1.0f);
        else for (int k = 0; k < 4; ++k) if (v.weights[k] > 0.0f) skin += jointMats[(size_t)v.joints[k]] * v.weights[k];
        rest[i].position = vec3(skin * vec4(v.position, 1.0f));
        rest[i].normal = glm::normalize(mat3(skin) * v.normal);
        rest[i].uv = v.uv;
    }
    m_restMesh = std::make_unique<Mesh>();
    m_restMesh->Upload(rest, indices);
    m_restMesh->path = path;
}

void SkinmeshFoundation::Draw() const
{
    if (!m_vao || indices.empty()) return;
    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, (GLsizei)indices.size(), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

bool SkinmeshFoundation::FileChanged() const
{
    std::error_code ec;
    if (!path.empty() && fs::last_write_time(path, ec) != m_sfTime && !ec) return true;
    if (!modelPath.empty()) { auto t = fs::last_write_time(modelPath, ec); if (!ec && t != m_modelTime) return true; }
    return false;
}

bool SkinmeshFoundation::CreateFoundationFile(const std::string& sfPath, const std::string& model, float scale)
{
    Json j;
    j["format"] = "SkinmeshFoundation";
    j["version"] = 1;
    j["model"] = fs::path(model).generic_string();
    j["importScale"] = scale;
    j["maxWeightsPerVertex"] = 4;
    j["notes"] = "Targets a skinned .fbx. Put it in a Skinmesh component; the bones go to the Skin Skeleton.";
    return Files::WriteAtomic(sfPath, j.dump(2) + "\n");
}

} // namespace BE
