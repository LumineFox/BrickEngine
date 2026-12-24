// =============================================================================
//  Collision.h  (Plugin)  -  Do two shapes touch, and how to push them apart.
//  Used by the physics step (PhysicsSystem.cpp) and the Character Controller.
//
//  Shapes (WorldShape): spheres, boxes (axis-aligned in the world) and capsules.
//  A capsule is reduced to the sphere on its line that's nearest the other shape,
//  so every pair ends up as sphere-sphere or sphere-box.
// =============================================================================
#pragma once
#include "Physics/Colliders.h"
#include <algorithm>
#include <cmath>

namespace BE {
namespace Collision {

struct Contact { vec3 normal { 0, 1, 0 }; float depth = 0.0f; };   // normal points from A to B

inline vec3 ClosestOnSegment(const vec3& a, const vec3& b, const vec3& p)
{
    vec3 ab = b - a;
    float len2 = glm::dot(ab, ab);
    float t = len2 > 1e-12f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return a + ab * t;
}

// The closest points between two segments (p1-q1 and p2-q2): c1 on the first, c2 on the second
inline void ClosestSegmentSegment(const vec3& p1, const vec3& q1, const vec3& p2, const vec3& q2, vec3& c1, vec3& c2)
{
    vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    float s = 0.0f, t = 0.0f;
    if (a <= 1e-12f && e <= 1e-12f) { c1 = p1; c2 = p2; return; }
    if (a <= 1e-12f) t = std::clamp(f / e, 0.0f, 1.0f);
    else {
        float c = glm::dot(d1, r);
        if (e <= 1e-12f) s = std::clamp(-c / a, 0.0f, 1.0f);
        else {
            float b = glm::dot(d1, d2), den = a * e - b * b;
            s = den > 1e-12f ? std::clamp((b * f - c * e) / den, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f)      { t = 0.0f; s = std::clamp(-c / a, 0.0f, 1.0f); }
            else if (t > 1.0f) { t = 1.0f; s = std::clamp((b - c) / a, 0.0f, 1.0f); }
        }
    }
    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
}

// The point on segment a-b nearest a box (the distance is convex along the segment: a ternary search finds it)
inline vec3 ClosestOnSegmentToBox(const vec3& a, const vec3& b, const vec3& mn, const vec3& mx)
{
    auto dist2 = [&](float t) { vec3 p = a + (b - a) * t; vec3 q = glm::clamp(p, mn, mx); return glm::dot(p - q, p - q); };
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 28; ++i) {
        float m1 = lo + (hi - lo) / 3.0f, m2 = hi - (hi - lo) / 3.0f;
        if (dist2(m1) <= dist2(m2)) hi = m2; else lo = m1;
    }
    float t = (lo + hi) * 0.5f;
    if (dist2(t) <= 1e-12f) {                              // the segment goes into the box: use its middle part inside
        float in0 = 1.0f, in1 = 0.0f;
        for (int i = 0; i <= 16; ++i) { float u = i / 16.0f; if (dist2(u) <= 1e-12f) { in0 = std::min(in0, u); in1 = std::max(in1, u); } }
        t = (in0 + in1) * 0.5f;
    }
    return a + (b - a) * t;
}

inline WorldShape SphereAt(const vec3& c, float r)
{
    WorldShape s;
    s.kind = WorldShape::Sphere;
    s.center = c;
    s.radius = r;
    s.min = c - vec3(r);
    s.max = c + vec3(r);
    return s;
}

inline bool SphereSphere(const WorldShape& a, const WorldShape& b, Contact& c)
{
    vec3 d = b.center - a.center;
    float dist = glm::length(d), r = a.radius + b.radius;
    if (dist >= r) return false;
    c.normal = dist > 1e-6f ? d / dist : vec3(0, 1, 0);
    c.depth = r - dist;
    return true;
}

// A turned box seen from inside it: points and directions into its own space (where it is -half .. half)
inline vec3 ToBox(const WorldShape& b, const vec3& p)   { return glm::transpose(b.axes) * (p - b.boxCenter); }
inline vec3 FromBoxDir(const WorldShape& b, const vec3& d) { return b.axes * d; }
inline WorldShape LinedUp(const WorldShape& b)          // the same box in its own space (for the lined-up tests)
{
    WorldShape l = b;
    l.oriented = false;
    l.min = -b.half;
    l.max = b.half;
    return l;
}

inline bool SphereBox(const WorldShape& s, const WorldShape& b, Contact& c)   // A = sphere, B = box
{
    if (b.oriented) {                                      // the same test inside the turned box
        WorldShape ls = s;
        ls.center = ToBox(b, s.center);
        WorldShape lb = LinedUp(b);
        if (!SphereBox(ls, lb, c)) return false;
        c.normal = FromBoxDir(b, c.normal);
        return true;
    }
    vec3 q = glm::clamp(s.center, b.min, b.max);
    vec3 diff = s.center - q;
    float dist = glm::length(diff);
    if (dist > 1e-6f) {
        if (dist >= s.radius) return false;
        c.normal = -diff / dist;
        c.depth = s.radius - dist;
        return true;
    }
    // Sphere center is inside the box: push out through the nearest face
    float best = 1e30f; vec3 outward(0, 1, 0);
    for (int i = 0; i < 3; ++i) {
        float toMin = s.center[i] - b.min[i], toMax = b.max[i] - s.center[i];
        if (toMin < best) { best = toMin; outward = vec3(0); outward[i] = -1.0f; }
        if (toMax < best) { best = toMax; outward = vec3(0); outward[i] = 1.0f; }
    }
    c.normal = -outward;
    c.depth = s.radius + best;
    return true;
}

// Two boxes, at least one turned: separating axes (3 + 3 face axes, 9 edge axes) - the axis they overlap
// least along is the way out
inline bool OrientedBoxBox(const WorldShape& a, const WorldShape& b, Contact& c)
{
    auto box = [](const WorldShape& s, vec3& center, mat3& axes, vec3& half) {
        if (s.oriented) { center = s.boxCenter; axes = s.axes; half = s.half; }
        else { center = (s.min + s.max) * 0.5f; axes = mat3(1.0f); half = (s.max - s.min) * 0.5f; }
    };
    vec3 ca, cb, ha, hb; mat3 aa, ab;
    box(a, ca, aa, ha);
    box(b, cb, ab, hb);
    vec3 d = cb - ca;
    float best = 1e30f; vec3 bestAxis(0, 1, 0);
    auto test = [&](vec3 axis) {
        float len = glm::length(axis);
        if (len < 1e-5f) return true;                      // parallel edges: no axis
        axis /= len;
        float ra = 0.0f, rb = 0.0f;
        for (int i = 0; i < 3; ++i) { ra += ha[i] * std::fabs(glm::dot(aa[i], axis)); rb += hb[i] * std::fabs(glm::dot(ab[i], axis)); }
        float overlap = ra + rb - std::fabs(glm::dot(d, axis));
        if (overlap <= 0.0f) return false;
        if (overlap < best) { best = overlap; bestAxis = glm::dot(d, axis) >= 0.0f ? axis : -axis; }
        return true;
    };
    for (int i = 0; i < 3; ++i) if (!test(aa[i]) || !test(ab[i])) return false;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (!test(glm::cross(aa[i], ab[j]))) return false;
    c.normal = bestAxis;                                   // from A to B
    c.depth = best;
    return true;
}

inline bool BoxBox(const WorldShape& a, const WorldShape& b, Contact& c)
{
    if (a.oriented || b.oriented) {
        vec3 bounds = glm::min(a.max, b.max) - glm::max(a.min, b.min);   // bounds first (cheap)
        if (bounds.x <= 0 || bounds.y <= 0 || bounds.z <= 0) return false;
        return OrientedBoxBox(a, b, c);
    }
    vec3 overlap = glm::min(a.max, b.max) - glm::max(a.min, b.min);
    if (overlap.x <= 0 || overlap.y <= 0 || overlap.z <= 0) return false;
    int axis = 0;
    if (overlap.y < overlap[axis]) axis = 1;
    if (overlap.z < overlap[axis]) axis = 2;
    float dir = ((b.min[axis] + b.max[axis]) - (a.min[axis] + a.max[axis])) >= 0 ? 1.0f : -1.0f;
    c.normal = vec3(0); c.normal[axis] = dir;
    c.depth = overlap[axis];
    return true;
}

// Turns capsules into the spheres on their lines that face the other shape
inline void Reduce(WorldShape& a, WorldShape& b)
{
    if (a.kind == WorldShape::Capsule && b.kind == WorldShape::Capsule) {
        vec3 ca, cb;
        ClosestSegmentSegment(a.a, a.b, b.a, b.b, ca, cb);
        a = SphereAt(ca, a.radius);
        b = SphereAt(cb, b.radius);
        return;
    }
    auto reduce = [](WorldShape& cap, const WorldShape& other) {
        vec3 p;
        if (other.kind == WorldShape::Sphere) p = ClosestOnSegment(cap.a, cap.b, other.center);
        else if (other.oriented) {                         // inside the turned box, then back out
            vec3 local = ClosestOnSegmentToBox(ToBox(other, cap.a), ToBox(other, cap.b), -other.half, other.half);
            p = other.boxCenter + other.axes * local;
        } else p = ClosestOnSegmentToBox(cap.a, cap.b, other.min, other.max);
        cap = SphereAt(p, cap.radius);
    };
    if (a.kind == WorldShape::Capsule) reduce(a, b);
    if (b.kind == WorldShape::Capsule) reduce(b, a);
}

inline bool Collide(WorldShape a, WorldShape b, Contact& c)
{
    // bounds first (cheap)
    if (a.kind != WorldShape::Box || b.kind != WorldShape::Box) {
        vec3 overlap = glm::min(a.max, b.max) - glm::max(a.min, b.min);
        if (overlap.x < 0 || overlap.y < 0 || overlap.z < 0) return false;
    }
    Reduce(a, b);
    if (a.kind == WorldShape::Sphere && b.kind == WorldShape::Sphere) return SphereSphere(a, b, c);
    if (a.kind == WorldShape::Sphere && b.kind == WorldShape::Box)    return SphereBox(a, b, c);
    if (a.kind == WorldShape::Box    && b.kind == WorldShape::Sphere) {
        if (!SphereBox(b, a, c)) return false;
        c.normal = -c.normal;
        return true;
    }
    return BoxBox(a, b, c);
}

// Ray against a capsule: distance t along the (normalized) ray to where it enters, or false
inline bool RayCapsule(const vec3& o, const vec3& d, const vec3& a, const vec3& b, float r, float maxT, float& t)
{
    auto dist = [&](float s) { vec3 p = o + d * s; return glm::length(p - ClosestOnSegment(a, b, p)); };
    if (dist(0.0f) <= r) { t = 0.0f; return true; }        // starts inside
    vec3 c1, c2;                                            // where the ray passes closest to the line
    ClosestSegmentSegment(o, o + d * maxT, a, b, c1, c2);
    float tClosest = glm::dot(c1 - o, d);
    if (glm::length(c1 - c2) > r) return false;
    float lo = 0.0f, hi = tClosest;                         // distance falls along the ray until there: find the entry
    for (int i = 0; i < 32; ++i) { float m = (lo + hi) * 0.5f; if (dist(m) > r) lo = m; else hi = m; }
    t = hi;
    return t <= maxT;
}

} // namespace Collision
} // namespace BE
