// =============================================================================
//  BallSpawner.cpp  -  Example of the Brickgamelibs plugin.
//  Drops a colorful bouncy ball every few seconds; each one disappears after
//  "Lifetime" seconds.  Uses only Brickgamelibs helpers (Timers, Bricks,
//  Transforms, MeshRenderers, Colliders, Bodies, Random).
// =============================================================================
#include "Engine.h"
using namespace BE;

class BallSpawner : public Component {
    BRICK_COMPONENT(BallSpawner)
public:
    float everySeconds = 0.75f;
    float lifetime = 4.0f;
    float spread = 1.5f;
    int   maxBalls = 25;

    void Reflect(Reflector& r) override {
        r.Field("Every Seconds", everySeconds, Range(0.05f, 5.0f));
        r.Field("Lifetime", lifetime);
        r.Field("Spread", spread);
        r.Field("Max Balls", maxBalls);
    }

    void Start() override {
        // Owner = our brick: if the spawner is destroyed, the timer stops too.
        Timers::Every(everySeconds, [this] { SpawnBall(); }, GetBrick());
    }

private:
    void SpawnBall() {
        if ((int)Bricks::FindAllNamed("Ball").size() >= maxBalls) return;
        vec2 offset = Random::InsideUnitCircle() * spread;
        vec3 pos = GetBrick()->WorldPosition() + vec3(offset.x, 0.0f, offset.y);

        Brick* ball = Bricks::SpawnShape(Bricks::Sphere, pos);
        BrickObjects::SetName(ball, "Ball");
        Transforms::SetUniformScale(ball, Random::Range(0.3f, 0.6f));
        MeshRenderers::SetColor(ball, Random::Color());
        Colliders::SetBounciness(ball, 0.6f);
        Comps::GetOrAdd<DynamicBone>(ball);
        Bodies::AddImpulse(ball, Random::InsideUnitSphere() * 2.0f);
        Bricks::Destroy(ball, lifetime);
    }
};

REGISTER_COMPONENT(BallSpawner, "Scripts/Ball Spawner")
