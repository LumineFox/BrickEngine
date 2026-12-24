// =============================================================================
//  PlayerMover.cpp  -  Example script: WASD / arrow keys to move, Space to jump.
//  Put it on a brick that has a Dynamic Bone (Rigidbody) and a collider.
//  In the editor: press Play, then click the Game view so it gets the keyboard.
// =============================================================================
#include "Engine.h"
using namespace BE;

class PlayerMover : public Component {
    BRICK_COMPONENT(PlayerMover)
public:
    float moveSpeed = 5.0f;
    float jumpImpulse = 5.0f;

    void Reflect(Reflector& r) override {
        r.Field("Move Speed", moveSpeed);
        r.Field("Jump Impulse", jumpImpulse);
    }

    void Start() override {
        m_body = GetComponent<DynamicBone>();
        if (!m_body) Log::Warn("PlayerMover on '%s' needs a Dynamic Bone component", GetBrick()->name.c_str());
    }

    void Update(float) override {
        if (!m_body) return;
        // Keep the falling speed (y) from physics, replace the walking speed (x/z)
        m_body->velocity.x = Input::Horizontal() * moveSpeed;
        m_body->velocity.z = -Input::Vertical() * moveSpeed;   // forward = -Z
        if (Input::GetKeyDown(Key::Space) && m_grounded) {
            m_body->AddImpulse(vec3(0.0f, jumpImpulse * m_body->mass, 0.0f));
            m_grounded = false;
        }
    }

    void OnCollisionEnter(Brick* other) override {
        // Very simple ground check: touched something below us
        if (other->WorldPosition().y < GetBrick()->WorldPosition().y) m_grounded = true;
    }

private:
    DynamicBone* m_body = nullptr;
    bool m_grounded = false;
};

REGISTER_COMPONENT(PlayerMover, "Scripts/Player Mover")
