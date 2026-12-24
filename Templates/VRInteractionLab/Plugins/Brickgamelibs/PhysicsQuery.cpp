#include "Brickgamelibs/PhysicsQuery.h"
#include "Physics/Colliders.h"
#include "Physics/Collision.h"
#include "Scene/Scene.h"
#include <cmath>
#include <limits>
#include <algorithm>
#include <map>
#include <vector>

namespace BE {

static bool RaySphere(const vec3& o, const vec3& d, const vec3& c, float r, float& t)
{
    vec3 oc = o - c;
    float b = glm::dot(oc, d), cc = glm::dot(oc, oc) - r * r;
    float disc = b * b - cc;
    if (disc < 0.0f) return false;
    float s = std::sqrt(disc);
    t = -b - s;
    if (t < 0.0f) t = -b + s;   // ray starts inside the sphere
    return t >= 0.0f;
}

static bool RayBox(const vec3& o, const vec3& d, const vec3& mn, const vec3& mx, float& t, vec3* normal = nullptr)
{
    float tmin = 0.0f, tmax = std::numeric_limits<float>::max();
    int face = -1; float faceSign = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-8f) { if (o[i] < mn[i] || o[i] > mx[i]) return false; continue; }
        float inv = 1.0f / d[i];
        float t1 = (mn[i] - o[i]) * inv, t2 = (mx[i] - o[i]) * inv;
        float sign = -1.0f;                                     // entering through the min side faces -axis
        if (t1 > t2) { std::swap(t1, t2); sign = 1.0f; }
        if (t1 > tmin) { tmin = t1; face = i; faceSign = sign; }
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    t = tmin;
    if (normal) { *normal = vec3(0.0f); if (face >= 0) (*normal)[face] = faceSign; else *normal = -d; }   // (started inside)
    return true;
}

// a ray against any collider shape (turned boxes too): distance and the surface's direction there
static bool RayShape(const WorldShape& s, const vec3& o, const vec3& d, float maxT, float& t, vec3& normal)
{
    if (s.kind == WorldShape::Sphere) {
        if (!RaySphere(o, d, s.center, s.radius, t)) return false;
        vec3 n = o + d * t - s.center;
        normal = glm::length(n) > 1e-6f ? glm::normalize(n) : -d;
        return true;
    }
    if (s.kind == WorldShape::Capsule) {
        if (!Collision::RayCapsule(o, d, s.a, s.b, s.radius, maxT, t)) return false;
        vec3 p = o + d * t, n = p - Collision::ClosestOnSegment(s.a, s.b, p);
        normal = glm::length(n) > 1e-6f ? glm::normalize(n) : -d;
        return true;
    }
    if (s.oriented) {                                           // inside the turned box, then back out
        vec3 n;
        if (!RayBox(Collision::ToBox(s, o), glm::transpose(s.axes) * d, -s.half, s.half, t, &n)) return false;
        normal = s.axes * n;
        return true;
    }
    return RayBox(o, d, s.min, s.max, t, &normal);
}

// The bricks with colliders in each scene, in hierarchy order: found again only when the scene's bricks or
// components change (Scene::StructureVersion) - a raycast doesn't search the whole scene every time
namespace {
    struct ColliderBrick { Brick* brick; std::vector<Collider*> colliders; };
    struct ColliderList { uint64_t version = 0; std::vector<ColliderBrick> bricks; };
    std::map<const Scene*, ColliderList> g_lists;

    const std::vector<ColliderBrick>& CollidersOf(const Scene& scene)
    {
        ColliderList& l = g_lists[&scene];
        if (l.version == scene.StructureVersion()) return l.bricks;
        if (g_lists.size() > 16)                             // scenes come and go
            for (auto it = g_lists.begin(); it != g_lists.end();) it = it->first == &scene ? std::next(it) : g_lists.erase(it);
        ColliderList& m = g_lists[&scene];
        m.bricks.clear();
        for (Brick* b : scene.AllBricksCached()) {
            std::vector<Collider*> cs = b->GetComponents<Collider>();
            if (!cs.empty()) m.bricks.push_back({ b, std::move(cs) });
        }
        m.version = scene.StructureVersion();
        return m.bricks;
    }
}

bool Physics::Raycast(const vec3& origin, const vec3& direction, float maxDistance, RaycastHit& hit, bool hitTriggers, int layers)
{
    Scene* scene = Scene::Active();
    if (!scene || glm::length(direction) < 1e-8f) return false;
    vec3 d = glm::normalize(direction);
    bool found = false;
    float best = maxDistance;
    for (const ColliderBrick& cb : CollidersOf(*scene)) {
        Brick* b = cb.brick;
        if (!b->IsActiveInHierarchy()) continue;
        for (Collider* c : cb.colliders) {
            if (!c->enabled || (c->isTrigger && !hitTriggers) || !(layers & LayerBit(c->layer))) continue;
            WorldShape s = c->GetWorldShape();
            float t;
            vec3 normal;
            bool ok = RayShape(s, origin, d, best, t, normal);
            if (ok && t <= best) {
                best = t;
                hit.brick = b; hit.collider = c; hit.distance = t; hit.point = origin + d * t; hit.normal = normal;
                found = true;
            }
        }
    }
    return found;
}

std::vector<Brick*> Physics::OverlapSphere(const vec3& center, float radius, bool includeTriggers, int layers)
{
    std::vector<Brick*> out;
    Scene* scene = Scene::Active();
    if (!scene) return out;
    for (const ColliderBrick& cb : CollidersOf(*scene)) {
        Brick* b = cb.brick;
        if (!b->IsActiveInHierarchy()) continue;
        for (Collider* c : cb.colliders) {
            if (!c->enabled || (c->isTrigger && !includeTriggers) || !(layers & LayerBit(c->layer))) continue;
            WorldShape s = c->GetWorldShape();
            bool touch = s.kind == WorldShape::Sphere  ? glm::length(s.center - center) <= s.radius + radius
                       : s.kind == WorldShape::Capsule ? glm::length(Collision::ClosestOnSegment(s.a, s.b, center) - center) <= s.radius + radius
                       : s.oriented ? glm::length(glm::clamp(Collision::ToBox(s, center), -s.half, s.half) - Collision::ToBox(s, center)) <= radius
                                                       : glm::length(glm::clamp(center, s.min, s.max) - center) <= radius;
            if (touch) { out.push_back(b); break; }
        }
    }
    return out;
}

} // namespace BE
