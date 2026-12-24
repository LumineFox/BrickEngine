// =============================================================================
//  DebugDraw.h  -  Colored lines drawn on top of the scene (grid, gizmos,
//  collider outlines).  Like Unity's Gizmos / Debug.DrawLine.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <vector>

namespace BE {

class DebugDraw {
public:
    static void Line(const vec3& a, const vec3& b, const vec4& color);
    static void Box(const mat4& world, const vec3& min, const vec3& max, const vec4& color);
    static void Sphere(const vec3& center, float radius, const vec4& color, int segments = 32);
    static void Grid(float size, float spacing, const vec4& color, const vec4& axisColor);
    static void Frustum(const mat4& inverseViewProj, const vec4& color);

    // Lines added between BeginOverlay/EndOverlay are drawn ON TOP of everything
    // (e.g. a skeleton inside a mesh).
    static void BeginOverlay();
    static void EndOverlay();

    // Draws everything queued since the last Flush, then clears the queue.
    static void Flush(const mat4& view, const mat4& projection, bool depthTest = true);
    static void Shutdown();
};

} // namespace BE
