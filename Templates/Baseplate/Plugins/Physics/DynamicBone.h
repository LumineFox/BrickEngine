// =============================================================================
//  DynamicBone.h  (Plugin)  -  Makes a Brick move with physics.
//  Unity equivalent: Rigidbody.  Needs a collider (Box / Sphere / Mesh) on the
//  same brick to bump into things.
// =============================================================================
#pragma once
#include "Scene/Component.h"

namespace BE {

class DynamicBone : public Component {
    BRICK_COMPONENT(DynamicBone)
public:
    float mass = 1.0f;
    float drag = 0.05f;          // air resistance
    bool  useGravity = true;
    bool  isKinematic = false;   // moved by scripts only, but still pushes others
    vec3  velocity { 0.0f };     // starting velocity (and the current one in Play mode)

    void AddForce(const vec3& force)     { m_force += force; }             // applied over the next step
    void AddImpulse(const vec3& impulse) { if (mass > 0.0f) velocity += impulse / mass; }   // instant kick

    float InverseMass() const { return (isKinematic || mass <= 0.0f) ? 0.0f : 1.0f / mass; }

    void Reflect(Reflector& r) override {
        r.Field("Mass", mass);
        r.Field("Drag", drag, Range(0.0f, 10.0f));
        r.Field("Use Gravity", useGravity);
        r.Field("Is Kinematic", isKinematic);
        r.Field("Velocity", velocity);
    }

    vec3 ConsumeForce() { vec3 f = m_force; m_force = vec3(0.0f); return f; }

private:
    vec3 m_force { 0.0f };
};

} // namespace BE
