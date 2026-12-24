// =============================================================================
//  PhysicsSystem.cpp  (Plugin)  -  Moves DynamicBones and resolves collisions.
//  Runs every fixed step (Project Settings > Physics > Fixed Timestep).
//
//  This is a small, readable physics step - good for learning and simple
//  games.  Swap it for Jolt / Bullet / PhysX later by replacing this file.
// =============================================================================
#include "Physics/DynamicBone.h"
#include "Physics/Colliders.h"
#include "Physics/Collision.h"
#include "Scene/Scene.h"
#include <set>
#include <map>
#include <cmath>
#include <algorithm>

namespace BE {

namespace {

struct Body {
    Collider*    collider;
    DynamicBone* bone;     // null = static
    WorldShape   shape;
};

using Collision::Contact;
using Collision::Collide;

void Notify(Brick* self, Brick* other, bool trigger, bool enter)
{
    std::vector<Component*> comps;
    for (auto& c : self->GetComponents()) comps.push_back(c.get());
    for (Component* c : comps) {
        if (!c->enabled) continue;
        if (trigger) enter ? c->OnTriggerEnter(other) : c->OnTriggerExit(other);
        else         enter ? c->OnCollisionEnter(other) : c->OnCollisionExit(other);
    }
}

} // namespace

class PhysicsSystem : public SceneSystem {
public:
    const char* Name() const override { return "Physics"; }

    // contacts are kept per scene (a Window Popup's scene has its own physics)
    void OnBeginPlay(Scene& scene) override { m_contacts.erase(&scene); m_cache.erase(&scene); }
    void OnEndPlay(Scene& scene) override   { m_contacts.erase(&scene); m_cache.erase(&scene); }

    void FixedUpdate(Scene& scene, float dt) override
    {
        const Cache& cache = CacheFor(scene);

        // 1) Integrate: gravity + forces -> velocity -> position
        for (const Entry& e : cache.entries) {
            Brick* b = e.brick;
            DynamicBone* bone = e.bone;
            if (!bone || !b->IsActiveInHierarchy()) continue;
            if (!bone->enabled || bone->isKinematic) continue;
            vec3 accel = bone->ConsumeForce() * bone->InverseMass();
            if (bone->useGravity) accel += scene.gravity;
            bone->velocity += accel * dt;
            bone->velocity *= 1.0f / (1.0f + bone->drag * dt);
            b->SetWorldPosition(b->WorldPosition() + bone->velocity * dt);
        }

        // 2) Gather colliders
        std::vector<Body>& bodies = m_bodies;
        bodies.clear();
        for (const Entry& e : cache.entries) {
            if (e.colliders.empty() || !e.brick->IsActiveInHierarchy()) continue;
            DynamicBone* bone = e.bone && e.bone->enabled ? e.bone : nullptr;
            for (Collider* c : e.colliders)      // (hitboxes are only for shots: physics leaves them out)
                if (c->enabled && c->layer != LayerHitbox) bodies.push_back({ c, bone, c->GetWorldShape() });
        }

        // 3) Detect + resolve. Broad phase: sort the bodies along X and only pair up those whose X ranges overlap
        //    (others can't touch: Collide would say no). The pairs are then handled in the same order as testing
        //    every pair would, so the results are exactly the same - just without testing far-apart pairs.
        std::vector<std::pair<uint32_t, uint32_t>>& pairs = m_pairs;
        FindPairs(bodies, pairs);
        std::set<Pair> now;
        for (const auto& ij : pairs) {
                Body& A = bodies[ij.first]; Body& B = bodies[ij.second];
                Brick* ba = A.collider->GetBrick(); Brick* bb = B.collider->GetBrick();
                if (ba == bb) continue;
                bool trigger = A.collider->isTrigger || B.collider->isTrigger;
                float invA = A.bone ? A.bone->InverseMass() : 0.0f;
                float invB = B.bone ? B.bone->InverseMass() : 0.0f;
                if (!trigger && invA + invB == 0.0f) continue;   // two static things
                Contact c;
                if (!Collide(A.shape, B.shape, c)) continue;
                now.insert(MakePair(ba->id, bb->id, trigger));
                if (trigger) continue;

                // push apart (by inverse mass)
                float total = invA + invB;
                if (invA > 0) ba->SetWorldPosition(ba->WorldPosition() - c.normal * (c.depth * invA / total));
                if (invB > 0) bb->SetWorldPosition(bb->WorldPosition() + c.normal * (c.depth * invB / total));

                // bounce + friction
                vec3 va = A.bone ? A.bone->velocity : vec3(0.0f);
                vec3 vb = B.bone ? B.bone->velocity : vec3(0.0f);
                vec3 rel = vb - va;
                float vn = glm::dot(rel, c.normal);
                if (vn < 0.0f) {
                    float e = std::max(A.collider->bounciness, B.collider->bounciness);
                    float jn = -(1.0f + e) * vn / total;
                    vec3 tangent = rel - vn * c.normal;
                    float mu = 0.5f * (A.collider->friction + B.collider->friction);
                    if (invA > 0) A.bone->velocity -= c.normal * (jn * invA) - tangent * (mu * invA / total);
                    if (invB > 0) B.bone->velocity += c.normal * (jn * invB) - tangent * (mu * invB / total);
                }
        }

        // 4) Enter / Exit events
        std::set<Pair>& before = m_contacts[&scene];
        std::set<Pair> old = before;
        before = now;
        for (const Pair& p : now)
            if (!old.count(p)) Fire(scene, p, true);
        for (const Pair& p : old)
            if (!now.count(p)) Fire(scene, p, false);
    }

    void OnBrickDestroyed(Scene& scene, Brick* b) override
    {
        auto found = m_contacts.find(&scene);
        if (found == m_contacts.end()) return;
        auto& contacts = found->second;
        for (auto it = contacts.begin(); it != contacts.end();)
            if (it->a == b->id || it->b == b->id) it = contacts.erase(it); else ++it;
    }

private:
    // Per scene: the bricks with a Dynamic Bone and/or colliders, in hierarchy order. Found again only when the
    // scene's bricks or components change (Scene::StructureVersion), not searched every physics step.
    struct Entry { Brick* brick; DynamicBone* bone; std::vector<Collider*> colliders; };
    struct Cache { uint64_t version = 0; std::vector<Entry> entries; };
    std::map<const Scene*, Cache> m_cache;
    std::vector<Body> m_bodies;                               // (kept: no new memory every step)
    std::vector<std::pair<uint32_t, uint32_t>> m_pairs;
    std::vector<uint32_t> m_order, m_active, m_odd, m_counts, m_fill;
    std::vector<std::pair<uint32_t, uint32_t>> m_sorted;

    const Cache& CacheFor(const Scene& scene)
    {
        Cache& c = m_cache[&scene];
        if (c.version == scene.StructureVersion()) return c;
        c.entries.clear();
        for (Brick* b : scene.AllBricksCached()) {
            Entry e{ b, b->GetComponent<DynamicBone>(), b->GetComponents<Collider>() };
            if (e.bone || !e.colliders.empty()) c.entries.push_back(std::move(e));
        }
        c.version = scene.StructureVersion();
        return c;
    }

    // Every pair (i < j) whose bounds overlap or touch on all three axes - a superset of what Collide accepts -
    // in the order the old "test every pair" loop used (by i, then j)
    static bool Overlap(const WorldShape& a, const WorldShape& b)
    {
        return a.min.y <= b.max.y && b.min.y <= a.max.y && a.min.z <= b.max.z && b.min.z <= a.max.z;
    }
    void FindPairs(const std::vector<Body>& bodies, std::vector<std::pair<uint32_t, uint32_t>>& pairs)
    {
        pairs.clear();
        m_order.clear(); m_active.clear(); m_odd.clear();
        const uint32_t n = (uint32_t)bodies.size();
        for (uint32_t i = 0; i < n; ++i) {
            const WorldShape& s = bodies[i].shape;
            bool finite = std::isfinite(s.min.x) && std::isfinite(s.max.x) && std::isfinite(s.min.y) && std::isfinite(s.max.y) &&
                          std::isfinite(s.min.z) && std::isfinite(s.max.z);
            if (finite) m_order.push_back(i);
            else m_odd.push_back(i);                           // (no usable bounds: paired with everything, as before)
        }
        std::sort(m_order.begin(), m_order.end(), [&](uint32_t a, uint32_t b) {
            float ma = bodies[a].shape.min.x, mb = bodies[b].shape.min.x;
            return ma != mb ? ma < mb : a < b;
        });
        for (uint32_t i : m_order) {
            const WorldShape& si = bodies[i].shape;
            size_t keep = 0;
            for (uint32_t a : m_active) {
                const WorldShape& sa = bodies[a].shape;
                if (sa.max.x < si.min.x) continue;             // ended before this one starts: done with it
                m_active[keep++] = a;
                if (Overlap(sa, si)) pairs.push_back(a < i ? std::make_pair(a, i) : std::make_pair(i, a));
            }
            m_active.resize(keep);
            m_active.push_back(i);
        }
        for (uint32_t o : m_odd)
            for (uint32_t i = 0; i < n; ++i)
                if (i != o) pairs.push_back(i < o ? std::make_pair(i, o) : std::make_pair(o, i));
        // in (i, j) order: count per i, place, then sort each i's few j's
        m_counts.assign(n + 1, 0);
        for (const auto& p : pairs) ++m_counts[p.first + 1];
        for (uint32_t i = 0; i < n; ++i) m_counts[i + 1] += m_counts[i];
        m_sorted.resize(pairs.size());
        m_fill.assign(m_counts.begin(), m_counts.end() - 1);
        for (const auto& p : pairs) m_sorted[m_fill[p.first]++] = p;
        for (uint32_t i = 0; i < n; ++i)
            if (m_counts[i + 1] - m_counts[i] > 1) std::sort(m_sorted.begin() + m_counts[i], m_sorted.begin() + m_counts[i + 1]);
        pairs.swap(m_sorted);
        if (!m_odd.empty()) pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    }

    struct Pair {
        uint64_t a, b; bool trigger;
        bool operator<(const Pair& o) const { return a != o.a ? a < o.a : b != o.b ? b < o.b : trigger < o.trigger; }
    };
    static Pair MakePair(uint64_t x, uint64_t y, bool t) { return x < y ? Pair{ x, y, t } : Pair{ y, x, t }; }

    void Fire(Scene& scene, const Pair& p, bool enter)
    {
        Brick* a = scene.Find(p.a);
        Brick* b = scene.Find(p.b);
        if (!a || !b) return;
        Notify(a, b, p.trigger, enter);
        if ((a = scene.Find(p.a)) && (b = scene.Find(p.b))) Notify(b, a, p.trigger, enter);
    }

    std::map<const Scene*, std::set<Pair>> m_contacts;
};

REGISTER_SYSTEM(PhysicsSystem)
REGISTER_COMPONENT(DynamicBone, "Physics/Dynamic Bone (Rigidbody)")

} // namespace BE
