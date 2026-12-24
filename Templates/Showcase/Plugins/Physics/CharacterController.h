// =============================================================================
//  CharacterController.h  (Plugin)  -  A capsule that walks: players and NPCs.
//  Unity equivalent: CharacterController.
//
//  The capsule is the character's "environment collider": it slides along walls,
//  walks up steps and slopes, stands on floors and keeps out of other characters.
//  It is not pushed around by physics; you move it:
//
//      CharacterController* cc = GetComponent<CharacterController>();
//      cc->Move(direction * speed * dt);            // walk (collides + slides)
//      if (cc->IsGrounded() && Input::GetKeyDown(Key::Space)) cc->Jump(5.0f);
//
//  Use Gravity (optional) makes it fall and land by itself. Shots should hit body
//  parts instead (colliders on the Hitbox layer): Physics::Raycast(..., Physics::Shots).
//  Lua: Characters.Move(brick, motion), Characters.IsGrounded(brick), Characters.Jump(brick, speed)
// =============================================================================
#pragma once
#include "Physics/Colliders.h"

namespace BE {

class CharacterController : public CapsuleCollider {
    BRICK_COMPONENT(CharacterController)
public:
    float stepHeight = 0.35f;        // walks up (and down) ledges this high: stairs; keeps it on the ground down slopes
    float slopeLimit = 50.0f;        // degrees: steeper ground counts as a wall
    bool  useGravity = true;         // falls and lands by itself
    float gravityScale = 1.0f;
    float pushPower = 1.0f;          // how hard it shoves Dynamic Bones it walks into (0 = not at all)
    vec3  velocity { 0.0f };         // falling / jumping speed (Move() adds walking on top)

    CharacterController();
    void Reflect(Reflector& r) override;
    void Update(float dt) override;

    enum Flags { None = 0, Sides = 1, Above = 2, Below = 4 };
    // Moves by `motion` (world units), sliding along whatever it bumps into. Returns what it touched (Flags).
    int  Move(const vec3& motion);
    bool IsGrounded() const { return m_grounded; }
    void Jump(float speed);          // only when standing on something
    // Puts it somewhere at once (teleports), then nudges it out of anything it lands in
    void Teleport(const vec3& feet);

private:
    bool m_grounded = false;
    float m_jumpTime = -1.0f;
    struct Obstacle;
    void Gather(std::vector<Obstacle>& out) const;
    int  Resolve(const std::vector<Obstacle>& obstacles, vec3& pushedTotal);
    int  Slide(const std::vector<Obstacle>& obstacles, const vec3& motion);
    bool m_onLedges = false;         // (during a Move while standing: ledges up to Step Height lift it instead of stopping it)
    float LedgeLift(const WorldShape& box, const WorldShape& mine) const;
};

} // namespace BE
