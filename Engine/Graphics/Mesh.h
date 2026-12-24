// =============================================================================
//  Mesh.h  -  Triangles on the GPU.  Built-in shapes + .obj loading.
//  Mesh paths:  "builtin:Cube", "builtin:Sphere", "builtin:Plane",
//               "builtin:Cylinder", or a file like "Assets/Models/Rock.obj"
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <string>
#include <vector>
#include <cstdint>

namespace BE {

struct Vertex {
    vec3 position;
    vec3 normal;
    vec2 uv;
};

class Mesh {
public:
    ~Mesh();

    void Upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    void Draw() const;

    vec3 boundsMin { -0.5f }, boundsMax { 0.5f };   // local-space box around the mesh
    std::string path;
    size_t TriangleCount() const { return m_indexCount / 3; }

    // CPU copy kept for picking / mesh colliders
    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;

    static Mesh* CreateCube();
    static Mesh* CreateSphere(int segments = 32, int rings = 16);
    static Mesh* CreatePlane(float size = 10.0f);
    static Mesh* CreateCylinder(int segments = 32);
    static Mesh* LoadOBJ(const std::string& path);   // nullptr on failure

private:
    unsigned int m_vao = 0, m_vbo = 0, m_ebo = 0;
    int m_indexCount = 0;
};

} // namespace BE
