#include "Graphics/Mesh.h"
#include "Core/Files.h"
#include "Graphics/GL.h"
#include "Core/Log.h"
#include <fstream>
#include <sstream>
#include <cmath>
#include <map>
#include <tuple>

namespace BE {

Mesh::~Mesh()
{
    if (m_ebo) glDeleteBuffers(1, &m_ebo);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
}

void Mesh::Upload(const std::vector<Vertex>& verts, const std::vector<uint32_t>& idx)
{
    vertices = verts;
    indices = idx;
    if (!verts.empty()) {
        boundsMin = boundsMax = verts[0].position;
        for (const Vertex& v : verts) { boundsMin = glm::min(boundsMin, v.position); boundsMax = glm::max(boundsMax, v.position); }
    }
    if (!m_vao) { glGenVertexArrays(1, &m_vao); glGenBuffers(1, &m_vbo); glGenBuffers(1, &m_ebo); }
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(Vertex)), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(uint32_t)), idx.data(), GL_STATIC_DRAW);
    // layout(location = 0) position, 1 normal, 2 uv
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glBindVertexArray(0);
    m_indexCount = (int)idx.size();
}

void Mesh::Draw() const
{
    if (!m_vao || m_indexCount == 0) return;
    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

// ---- Built-in shapes ------------------------------------------------------------
Mesh* Mesh::CreateCube()
{
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    const vec3 normals[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    for (const vec3& n : normals) {
        vec3 up = std::fabs(n.y) > 0.5f ? vec3(0, 0, 1) : vec3(0, 1, 0);
        vec3 right = glm::cross(up, n);
        uint32_t base = (uint32_t)v.size();
        const vec2 corners[4] = { {-1,-1}, {1,-1}, {1,1}, {-1,1} };
        for (const vec2& c : corners) {
            vec3 p = 0.5f * (n + right * c.x + up * c.y);
            v.push_back({ p, n, (c + 1.0f) * 0.5f });
        }
        i.insert(i.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
    Mesh* m = new Mesh(); m->Upload(v, i); m->path = "builtin:Cube"; return m;
}

Mesh* Mesh::CreateSphere(int segments, int rings)
{
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    const float PI = 3.14159265358979f;
    for (int r = 0; r <= rings; ++r) {
        float phi = PI * (float)r / (float)rings;
        for (int s = 0; s <= segments; ++s) {
            float theta = 2.0f * PI * (float)s / (float)segments;
            vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            v.push_back({ n * 0.5f, n, vec2((float)s / segments, 1.0f - (float)r / rings) });
        }
    }
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < segments; ++s) {
            uint32_t a = (uint32_t)(r * (segments + 1) + s), b = a + (uint32_t)segments + 1;
            idx.insert(idx.end(), { a, a + 1, b, b, a + 1, b + 1 });
        }
    Mesh* m = new Mesh(); m->Upload(v, idx); m->path = "builtin:Sphere"; return m;
}

Mesh* Mesh::CreatePlane(float size)
{
    float h = size * 0.5f;
    std::vector<Vertex> v = {
        { {-h, 0,  h}, {0,1,0}, {0,0} }, { { h, 0,  h}, {0,1,0}, {1,0} },
        { { h, 0, -h}, {0,1,0}, {1,1} }, { {-h, 0, -h}, {0,1,0}, {0,1} },
    };
    std::vector<uint32_t> i = { 0, 1, 2, 0, 2, 3 };
    Mesh* m = new Mesh(); m->Upload(v, i); m->path = "builtin:Plane"; return m;
}

Mesh* Mesh::CreateCylinder(int segments)
{
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    const float PI = 3.14159265358979f;
    // side
    for (int s = 0; s <= segments; ++s) {
        float t = 2.0f * PI * (float)s / (float)segments;
        vec3 n(std::cos(t), 0, std::sin(t));
        v.push_back({ vec3(n.x * 0.5f, -1.0f, n.z * 0.5f), n, vec2((float)s / segments, 0) });
        v.push_back({ vec3(n.x * 0.5f,  1.0f, n.z * 0.5f), n, vec2((float)s / segments, 1) });
    }
    for (int s = 0; s < segments; ++s) {
        uint32_t a = (uint32_t)s * 2;
        idx.insert(idx.end(), { a, a + 1, a + 2, a + 2, a + 1, a + 3 });
    }
    // caps
    for (int cap = 0; cap < 2; ++cap) {
        float y = cap ? 1.0f : -1.0f;
        vec3 n(0, y, 0);
        uint32_t center = (uint32_t)v.size();
        v.push_back({ vec3(0, y, 0), n, vec2(0.5f) });
        for (int s = 0; s <= segments; ++s) {
            float t = 2.0f * PI * (float)s / (float)segments;
            v.push_back({ vec3(std::cos(t) * 0.5f, y, std::sin(t) * 0.5f), n, vec2(std::cos(t), std::sin(t)) * 0.5f + 0.5f });
        }
        for (int s = 0; s < segments; ++s) {
            uint32_t a = center + 1 + (uint32_t)s;
            if (cap) idx.insert(idx.end(), { center, a + 1, a });
            else     idx.insert(idx.end(), { center, a, a + 1 });
        }
    }
    Mesh* m = new Mesh(); m->Upload(v, idx); m->path = "builtin:Cylinder"; return m;
}

// ---- OBJ loader (positions, uvs, normals; polygons are fan-triangulated) ----
Mesh* Mesh::LoadOBJ(const std::string& path)
{
    std::string fText_;   // the game archive first (built games), then the disk
    bool fFound_ = Files::ReadAll(path, fText_);
    std::istringstream f(fText_);
    if (!fFound_) { Log::Error("Model not found: %s", path.c_str()); return nullptr; }

    std::vector<vec3> positions, normals;
    std::vector<vec2> uvs;
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    std::map<std::tuple<int, int, int>, uint32_t> unique;   // v/vt/vn -> vertex index
    bool missingNormals = false;

    auto fixIndex = [](int i, size_t count) { return i < 0 ? (int)count + i : i - 1; };

    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ls(line);
        std::string tag; ls >> tag;
        if (tag == "v")  { vec3 p; ls >> p.x >> p.y >> p.z; positions.push_back(p); }
        else if (tag == "vn") { vec3 n; ls >> n.x >> n.y >> n.z; normals.push_back(n); }
        else if (tag == "vt") { vec2 t; ls >> t.x >> t.y; uvs.push_back(t); }
        else if (tag == "f") {
            std::vector<uint32_t> face;
            std::string token;
            while (ls >> token) {
                int vi = 0, ti = 0, ni = 0;
                bool hasT = false, hasN = false;
                size_t s1 = token.find('/');
                vi = std::stoi(token.substr(0, s1));
                if (s1 != std::string::npos) {
                    size_t s2 = token.find('/', s1 + 1);
                    std::string t = token.substr(s1 + 1, s2 == std::string::npos ? std::string::npos : s2 - s1 - 1);
                    if (!t.empty()) { ti = std::stoi(t); hasT = true; }
                    if (s2 != std::string::npos && s2 + 1 < token.size()) { ni = std::stoi(token.substr(s2 + 1)); hasN = true; }
                }
                int p = fixIndex(vi, positions.size());
                int t = hasT ? fixIndex(ti, uvs.size()) : -1;
                int n = hasN ? fixIndex(ni, normals.size()) : -1;
                if (p < 0 || p >= (int)positions.size()) continue;
                auto key = std::make_tuple(p, t, n);
                auto it = unique.find(key);
                if (it == unique.end()) {
                    Vertex v{};
                    v.position = positions[(size_t)p];
                    v.uv = (t >= 0 && t < (int)uvs.size()) ? uvs[(size_t)t] : vec2(0.0f);
                    if (n >= 0 && n < (int)normals.size()) v.normal = normals[(size_t)n];
                    else missingNormals = true;
                    unique[key] = (uint32_t)verts.size();
                    face.push_back((uint32_t)verts.size());
                    verts.push_back(v);
                } else face.push_back(it->second);
            }
            for (size_t k = 1; k + 1 < face.size(); ++k)
                idx.insert(idx.end(), { face[0], face[k], face[k + 1] });
        }
    }
    if (verts.empty() || idx.empty()) { Log::Error("Model has no faces: %s", path.c_str()); return nullptr; }

    if (missingNormals) {   // smooth normals from the triangles
        for (Vertex& v : verts) v.normal = vec3(0.0f);
        for (size_t k = 0; k + 2 < idx.size(); k += 3) {
            Vertex& a = verts[idx[k]]; Vertex& b = verts[idx[k + 1]]; Vertex& c = verts[idx[k + 2]];
            vec3 n = glm::cross(b.position - a.position, c.position - a.position);
            a.normal += n; b.normal += n; c.normal += n;
        }
        for (Vertex& v : verts) v.normal = glm::length(v.normal) > 0.0f ? glm::normalize(v.normal) : vec3(0, 1, 0);
    }
    Mesh* m = new Mesh();
    m->Upload(verts, idx);
    m->path = path;
    Log::Info("Loaded model %s (%zu triangles)", path.c_str(), idx.size() / 3);
    return m;
}

} // namespace BE
