// =============================================================================
//  NoodleWiggle.cpp  -  Example: posing a Skinmesh's bones from a script.
//  Put it on a brick with a Skinmesh + Skin Skeleton. While playing, every
//  bone after the first swings back and forth - the mesh bends with them.
// =============================================================================
#include "Engine.h"
#include <cmath>
using namespace BE;

class NoodleWiggle : public Component {
    BRICK_COMPONENT(NoodleWiggle)
public:
    float speed = 2.0f;
    float degrees = 35.0f;

    void Reflect(Reflector& r) override {
        r.Field("Speed", speed);
        r.Field("Degrees", degrees, Range(0.0f, 90.0f));
    }

    void Update(float dt) override {
        m_time += dt;
        int count = Skins::BoneCount(GetBrick());
        for (int i = 1; i < count; ++i) {   // bone 0 is the root: leave it
            float swing = std::sin(m_time * speed + i * 0.8f) * degrees;
            Skins::SetBoneRotation(GetBrick(), i, vec3(0.0f, 0.0f, swing));
        }
    }

private:
    float m_time = 0.0f;
};

REGISTER_COMPONENT(NoodleWiggle, "Scripts/Noodle Wiggle")
