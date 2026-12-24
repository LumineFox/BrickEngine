#include "Physics/Colliders.h"
#include "Rendering/MeshRenderer.h"
#include "Graphics/Mesh.h"
#include "Graphics/DebugDraw.h"
#include "Scene/Brick.h"
#include <algorithm>
#include <cmath>

namespace BE {

// A local box (min..max) transformed by m: its world-space AABB, plus the turned box itself when it isn't
// lined up with the world axes (a ramp: walkable, not a solid block the size of its bounds)
static WorldShape BoxFromLocal(const mat4& m, const vec3& mn, const vec3& mx)
{
    WorldShape s;
    s.kind = WorldShape::Box;
    s.min = vec3(1e30f); s.max = vec3(-1e30f);
    for (int i = 0; i < 8; ++i) {
        vec3 local((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
        vec3 w = vec3(m * vec4(local, 1.0f));
        s.min = glm::min(s.min, w);
        s.max = glm::max(s.max, w);
    }
    bool lined = true;                                         // each axis along a world axis (turned 0 / 90 / 180 ...)
    for (int c = 0; c < 3 && lined; ++c) {
        vec3 col = vec3(m[c]);
        float len = glm::length(col), big = std::max(std::fabs(col.x), std::max(std::fabs(col.y), std::fabs(col.z)));
        lined = len < 1e-9f || big >= len * 0.99999f;
    }
    if (!lined) {
        s.oriented = true;
        s.boxCenter = vec3(m * vec4((mn + mx) * 0.5f, 1.0f));
        for (int c = 0; c < 3; ++c) {
            vec3 col = vec3(m[c]);
            float len = glm::length(col);
            s.axes[c] = len > 1e-9f ? col / len : vec3(c == 0, c == 1, c == 2);
            s.half[c] = (mx[c] - mn[c]) * 0.5f * len;
        }
    }
    return s;
}

void Collider::DrawGizmo(const vec4& color) const
{
    WorldShape s = GetWorldShape();
    if (s.oriented) {                                          // the turned box itself
        mat4 m(vec4(s.axes[0], 0.0f), vec4(s.axes[1], 0.0f), vec4(s.axes[2], 0.0f), vec4(s.boxCenter, 1.0f));
        DebugDraw::Box(m, -s.half, s.half, color);
    } else DebugDraw::Box(mat4(1.0f), s.min, s.max, color);
}

WorldShape BoxCollider::GetWorldShape() const
{
    vec3 half = size * 0.5f;
    return BoxFromLocal(GetBrick()->WorldMatrix(), center - half, center + half);
}

WorldShape SphereCollider::GetWorldShape() const
{
    mat4 m = GetBrick()->WorldMatrix();
    WorldShape s;
    s.kind = WorldShape::Sphere;
    s.center = vec3(m * vec4(center, 1.0f));
    float sx = glm::length(vec3(m[0])), sy = glm::length(vec3(m[1])), sz = glm::length(vec3(m[2]));
    s.radius = radius * std::max(sx, std::max(sy, sz));
    s.min = s.center - vec3(s.radius);
    s.max = s.center + vec3(s.radius);
    return s;
}

void SphereCollider::DrawGizmo(const vec4& color) const
{
    WorldShape s = GetWorldShape();
    DebugDraw::Sphere(s.center, s.radius, color);
}

WorldShape CapsuleCollider::GetWorldShape() const
{
    mat4 m = GetBrick()->WorldMatrix();
    vec3 scale(glm::length(vec3(m[0])), glm::length(vec3(m[1])), glm::length(vec3(m[2])));
    int d = std::clamp(direction, 0, 2);
    float across = 0.0f;
    for (int i = 0; i < 3; ++i) if (i != d) across = std::max(across, scale[i]);
    WorldShape s;
    s.kind = WorldShape::Capsule;
    s.radius = radius * across;
    vec3 axis = glm::normalize(vec3(m[d]));
    float half = std::max(0.0f, height * scale[d] * 0.5f - s.radius);
    vec3 c = vec3(m * vec4(center, 1.0f));
    s.a = c - axis * half;
    s.b = c + axis * half;
    s.center = c;
    s.min = glm::min(s.a, s.b) - vec3(s.radius);
    s.max = glm::max(s.a, s.b) + vec3(s.radius);
    return s;
}

void CapsuleCollider::DrawGizmo(const vec4& color) const
{
    WorldShape s = GetWorldShape();
    DebugDraw::Sphere(s.a, s.radius, color, 20);
    DebugDraw::Sphere(s.b, s.radius, color, 20);
    vec3 axis = s.b - s.a;
    vec3 side = std::fabs(axis.y) > 0.9f * glm::length(axis) || glm::length(axis) < 1e-5f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    vec3 u = glm::normalize(glm::cross(glm::length(axis) > 1e-5f ? axis : vec3(0, 1, 0), side)) * s.radius;
    vec3 v = glm::normalize(glm::cross(glm::length(axis) > 1e-5f ? axis : vec3(0, 1, 0), u)) * s.radius;
    for (vec3 o : { u, -u, v, -v }) DebugDraw::Line(s.a + o, s.b + o, color);
}

WorldShape MeshCollider::GetWorldShape() const
{
    vec3 mn(-0.5f), mx(0.5f);
    if (MeshRenderer* mr = GetComponent<MeshRenderer>())
        if (Mesh* mesh = mr->GetMesh()) { mn = mesh->boundsMin; mx = mesh->boundsMax; }
    // Give flat meshes (planes) a little thickness so things don't fall through
    for (int i = 0; i < 3; ++i) if (mx[i] - mn[i] < 0.02f) { mn[i] -= 0.01f; mx[i] += 0.01f; }
    return BoxFromLocal(GetBrick()->WorldMatrix(), mn + center, mx + center);
}

REGISTER_COMPONENT(BoxCollider,    "Physics/Box Collider")
REGISTER_COMPONENT(SphereCollider, "Physics/Sphere Collider")
REGISTER_COMPONENT(CapsuleCollider, "Physics/Capsule Collider")
REGISTER_COMPONENT(MeshCollider,   "Physics/Mesh Collider")

} // namespace BE
