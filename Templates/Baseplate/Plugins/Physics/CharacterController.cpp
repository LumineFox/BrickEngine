// CharacterController.cpp - a capsule that walks (see CharacterController.h).
//
// How Move() works ("collide and slide"): the motion is cut into small steps (less than half the capsule's
// radius, so it can't pass through thin walls); after each step the capsule is pushed out of everything it
// overlaps. Pushed sideways = it slides along the wall; pushed up = it stands on something. A sideways move
// that gets blocked is tried once more lifted by Step Height and set down again: that's how it climbs stairs.
// Walking off a step or down a slope it steps down (up to Step Height) onto the ground below instead of
// flying off the edge and falling - only a real drop (or a jump) makes it fall.
#include <map>
#include "Physics/CharacterController.h"
#include "Physics/Collision.h"
#include "Physics/DynamicBone.h"
#include "Scene/Scene.h"
#include <algorithm>
#include <cmath>

namespace BE {

struct CharacterController::Obstacle {
    WorldShape   shape;
    Brick*       brick = nullptr;
    DynamicBone* bone = nullptr;      // a physics body it can shove (not kinematic)
};

CharacterController::CharacterController()
{
    radius = 0.3f;
    height = 1.8f;
    direction = 1;
    center = vec3(0.0f, 0.9f, 0.0f);   // the brick's position is the feet
    layer = LayerCharacter;
}

void CharacterController::Reflect(Reflector& r)
{
    r.Field("Center", center, Tooltip("The capsule's middle, from the brick (the brick is at the feet: half the height up)"));
    r.Field("Radius", radius);
    r.Field("Height", height);
    r.Field("Step Height", stepHeight, Tooltip("Walks up and down ledges and stairs this high, and stays on the ground walking down slopes (0 = no stepping)"));
    r.Field("Slope Limit", slopeLimit, Range(0.0f, 89.0f));
    r.Field("Use Gravity", useGravity, Tooltip("Falls and lands by itself. Off: stays at its height (flying, ladders), still stopped by walls"));
    r.Field("Gravity Scale", gravityScale);
    r.Field("Push Power", pushPower, Tooltip("How hard it shoves Dynamic Bones it walks into (0 = not at all)"));
    r.Enum("Layer", layer, { "Default", "Character", "Hitbox" });
    r.Field("Velocity", velocity);
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("The character's environment collider: walls stop it, it stands on floors and climbs steps. "
               "Move it from a script with Move(); shots should hit its body's Hitbox colliders instead.");
}

// The bricks with colliders in each scene (hierarchy order), found again only when the scene's bricks or
// components change - a Move doesn't search the whole scene each time
namespace {
    struct ColliderBrick { Brick* brick; DynamicBone* bone; std::vector<Collider*> colliders; };
    struct ColliderList { uint64_t version = 0; std::vector<ColliderBrick> bricks; };
    std::map<const Scene*, ColliderList> g_colliderLists;

    const ColliderList& CollidersOf(const Scene& scene)
    {
        ColliderList& l = g_colliderLists[&scene];
        if (l.version == scene.StructureVersion()) return l;
        if (g_colliderLists.size() > 16)                   // scenes come and go
            for (auto it = g_colliderLists.begin(); it != g_colliderLists.end();) it = it->first == &scene ? std::next(it) : g_colliderLists.erase(it);
        ColliderList& m = g_colliderLists[&scene];
        m.bricks.clear();
        for (Brick* b : scene.AllBricksCached()) {
            std::vector<Collider*> cs = b->GetComponents<Collider>();
            if (!cs.empty()) m.bricks.push_back({ b, b->GetComponent<DynamicBone>(), std::move(cs) });
        }
        m.version = scene.StructureVersion();
        return m;
    }
}

void CharacterController::Gather(std::vector<Obstacle>& out) const
{
    Scene* scene = GetScene();
    Brick* me = GetBrick();
    if (!scene) return;
    for (const ColliderBrick& cb : CollidersOf(*scene).bricks) {
        Brick* b = cb.brick;
        if (!b->IsActiveInHierarchy()) continue;
        bool mine = false;                                     // its own body (hitboxes, hands ...) never blocks it
        for (const Brick* p = b; p; p = p->GetParent()) if (p == me) { mine = true; break; }
        if (mine) continue;
        DynamicBone* bone = cb.bone;
        if (bone && (!bone->enabled || bone->isKinematic)) bone = nullptr;
        for (Collider* c : cb.colliders)
            if (c->enabled && !c->isTrigger && c->layer != LayerHitbox) out.push_back({ c->GetWorldShape(), b, bone });
    }
}

// Stairs and kerbs: while it stands, a (lined-up) box whose top is no higher than Step Height above its feet
// doesn't stop it - the round bottom of the capsule rides up onto the box's edge, like a ball onto a kerb, and
// goes down the far side of a step the same way. How far up it has to go now (0 = not a ledge).
float CharacterController::LedgeLift(const WorldShape& box, const WorldShape& mine) const
{
    if (!m_onLedges || box.kind != WorldShape::Box || box.oriented || mine.kind != WorldShape::Capsule) return 0.0f;
    vec3 low = mine.a.y < mine.b.y ? mine.a : mine.b;           // the bottom end's ball
    float r = mine.radius, feet = low.y - r, top = box.max.y;
    if (top <= feet || top - feet > stepHeight + 1e-3f) return 0.0f;
    float dx = std::max(std::max(box.min.x - low.x, low.x - box.max.x), 0.0f);
    float dz = std::max(std::max(box.min.z - low.z, low.z - box.max.z), 0.0f);
    float h2 = dx * dx + dz * dz;
    if (h2 >= r * r) return 0.0f;
    return top + std::sqrt(r * r - h2) - low.y;                 // the ball resting on the edge (on top: on the face)
}

int CharacterController::Resolve(const std::vector<Obstacle>& obstacles, vec3& pushedTotal)
{
    int flags = None;
    const float cosSlope = std::cos(glm::radians(std::clamp(slopeLimit, 0.0f, 89.0f)));
    Brick* me = GetBrick();
    for (int iter = 0; iter < 4; ++iter) {
        bool moved = false;
        for (const Obstacle& o : obstacles) {
            WorldShape mine = GetWorldShape();
            Collision::Contact c;
            if (!Collision::Collide(mine, o.shape, c) || c.depth < 1e-5f) continue;
            vec3 out = -c.normal;                              // the way it gets pushed
            if (o.bone && pushPower > 0.0f) {                  // a loose physics body: shove it instead
                float share = std::clamp(1.0f / (1.0f + o.bone->mass), 0.2f, 0.9f);
                o.brick->SetWorldPosition(o.brick->WorldPosition() + c.normal * c.depth * share);
                vec3 v = c.normal * pushPower * 2.0f;
                v.y = std::max(0.0f, v.y);
                if (glm::dot(o.bone->velocity, c.normal) < glm::length(v)) o.bone->velocity += v * 0.5f;
                me->SetWorldPosition(me->WorldPosition() + out * c.depth * (1.0f - share));
                pushedTotal += out * c.depth * (1.0f - share);
                flags |= Sides;
                moved = true;
                continue;
            }
            vec3 push = out * (c.depth + 0.0005f);
            if (out.y >= cosSlope) {                           // standing on it: push straight up (no sliding down)
                flags |= Below;
                push = vec3(0.0f, c.depth / std::max(out.y, 0.2f) + 0.0005f, 0.0f);
            } else if (out.y <= -0.7f) flags |= Above;         // a ceiling
            else if (float dy = LedgeLift(o.shape, mine); dy > 0.0f) {
                flags |= Below;                                // a ledge no higher than Step Height: ride up onto its edge
                push = vec3(0.0f, dy + 0.0005f, 0.0f);
            } else {
                flags |= Sides;                                // a wall: only sideways (a steep slope doesn't lift it)
                if (push.y > 0.0f) push.y = 0.0f;
                if (glm::length(push) < 1e-6f) push = vec3(out.x, 0.0f, out.z) * c.depth;
            }
            me->SetWorldPosition(me->WorldPosition() + push);
            pushedTotal += push;
            moved = true;
        }
        if (!moved) break;
    }
    return flags;
}

int CharacterController::Slide(const std::vector<Obstacle>& obstacles, const vec3& motion)
{
    Brick* me = GetBrick();
    float len = glm::length(motion);
    int steps = std::clamp((int)std::ceil(len / std::max(radius * 0.4f, 0.02f)), 1, 64);
    vec3 step = motion / (float)steps;
    int flags = None;
    vec3 pushed(0.0f);
    for (int i = 0; i < steps; ++i) {
        me->SetWorldPosition(me->WorldPosition() + step);
        flags |= Resolve(obstacles, pushed);
    }
    return flags;
}

int CharacterController::Move(const vec3& motion)
{
    Brick* me = GetBrick();
    if (!me || !GetScene()) return None;
    std::vector<Obstacle> obstacles;
    Gather(obstacles);

    vec3 flat(motion.x, 0.0f, motion.z), up(0.0f, motion.y, 0.0f);
    vec3 start = me->WorldPosition();
    bool wasGrounded = m_grounded;
    m_onLedges = wasGrounded && stepHeight > 0.0f;
    int flags = Slide(obstacles, flat);

    // blocked sideways while standing: try it as a step (up, across, back down)
    if ((flags & Sides) && stepHeight > 0.0f && m_grounded && glm::length(flat) > 1e-5f) {
        vec3 after = me->WorldPosition();
        float got = glm::length(vec3(after.x - start.x, 0.0f, after.z - start.z));
        me->SetWorldPosition(start);
        int f = Slide(obstacles, vec3(0.0f, stepHeight, 0.0f));
        if (!(f & Above)) {
            f = Slide(obstacles, flat);
            f |= Slide(obstacles, vec3(0.0f, -stepHeight - 0.02f, 0.0f));
        }
        vec3 stepped = me->WorldPosition();
        float gotStepping = glm::length(vec3(stepped.x - start.x, 0.0f, stepped.z - start.z));
        if ((f & Below) && gotStepping > got + 1e-3f && stepped.y - start.y <= stepHeight + 0.01f) flags = (f & ~Above) | (flags & Sides);
        else me->SetWorldPosition(after);
    }

    // down slopes and stairs: step down onto the ground below (no closer than Step Height: a real drop falls)
    if (wasGrounded && useGravity && stepHeight > 0.0f && glm::length(flat) > 1e-5f && motion.y <= 0.0f &&
        velocity.y <= 0.0f && !(flags & Below)) {
        vec3 before = me->WorldPosition();
        int f = Slide(obstacles, vec3(0.0f, -(stepHeight + 0.02f), 0.0f));
        if (f & Below) flags |= Below;
        else me->SetWorldPosition(before);
    }

    if (std::fabs(motion.y) > 1e-7f || glm::length(flat) < 1e-7f) flags |= Slide(obstacles, up);
    m_onLedges = false;
    if (motion.y < 0.0f || (flags & Below)) m_grounded = (flags & Below) != 0;
    if (motion.y > 0.0f && !(flags & Below)) m_grounded = false;
    return flags;
}

void CharacterController::Update(float dt)
{
    Scene* scene = GetScene();
    if (!scene || dt <= 0.0f) return;
    if (useGravity) {
        if (m_grounded && velocity.y <= 0.0f) velocity.y = -1.0f;        // keeps its feet on the ground (and down slopes)
        else velocity.y += scene->gravity.y * gravityScale * dt;
        velocity.y = std::max(velocity.y, -55.0f);
    } else if (m_jumpTime < 0.0f) velocity.y = 0.0f;
    int f = Move(velocity * dt);                                          // (zero motion still pushes it out of walls)
    if ((f & Above) && velocity.y > 0.0f) velocity.y = 0.0f;
    if ((f & Below) && velocity.y < 0.0f) velocity.y = useGravity ? -1.0f : 0.0f;
    if (!useGravity && m_jumpTime >= 0.0f) { m_jumpTime -= dt; if (m_jumpTime < 0.0f) velocity.y = 0.0f; }
}

void CharacterController::Jump(float speed)
{
    if (!m_grounded) return;
    velocity.y = speed;
    m_grounded = false;
    if (!useGravity) m_jumpTime = 0.25f;
}

void CharacterController::Teleport(const vec3& feet)
{
    if (!GetBrick()) return;
    GetBrick()->SetWorldPosition(feet);
    velocity = vec3(0.0f);
    Move(vec3(0.0f));
}

REGISTER_COMPONENT(CharacterController, "Physics/Character Controller")

} // namespace BE
