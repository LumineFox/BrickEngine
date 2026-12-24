// =============================================================================
//  ParticleSystem.h  (Plugin)  -  fire, smoke, sparks, rain, magic, fireworks...
//
//  Brick > Effects > Particle System, or Add Component > Effects > Particle System.
//  The Inspector shows it in sections. "Main", "Emission", "Shape" and "Renderer"
//  are what every effect needs; every other section is a feature you switch on
//  with its checkbox only when you want it (Color over Lifetime, Trails, Noise,
//  Collision ...). Switched-off sections cost nothing.
//
//  Particles shoot out along the brick's Up (green arrow). Select the brick to
//  watch it play in the Scene view. The look comes from a Particle Material
//  (.pmat - Project > Create > Particle Material) in the Renderer section:
//  Blend Mode Additive for glowing things, Transparent for smoke.
//
//  From C++:  auto* ps = GetComponent<ParticleSystem>();  ps->Emit(50);  ps->Stop();
//  Or Brickgamelibs:  ParticleSystems::Play(brick)  (Lua: ParticleSystems.Play(brick))
// =============================================================================
#pragma once
#include "Engine.h"
#include "Rendering/RenderHooks.h"
#include <random>
#include <chrono>

namespace BE {

// A number that changes over a particle's life (or along a trail): t goes 0 -> 1
struct ParticleCurve {
    enum Shape { Constant = 0, Linear, EaseIn, EaseOut, Smooth, GrowThenShrink, Custom };
    int   shape = Linear;
    float from = 1.0f, to = 0.0f;
    std::vector<vec2> points;            // Custom: (t 0..1, value)
    float Evaluate(float t) const;
    void  Reflect(Reflector& r, const std::string& name);
};

// A color that changes over a particle's life (alpha included)
struct ParticleGradient {
    struct Key { float time = 0.0f; vec4 color { 1.0f }; };
    std::vector<Key> keys;
    vec4 Evaluate(float t) const;
    void Reflect(Reflector& r, const std::string& name);
    static ParticleGradient Make(const vec4& from, const vec4& to);
};

class ParticleSystem : public Component, public IRenderable, public ILightSource, public IGizmoSource {
    BRICK_COMPONENT(ParticleSystem)
public:
    enum Space      { Local = 0, World = 1 };
    enum ShapeType  { Cone = 0, Sphere, Hemisphere, Box, Circle, Edge, Point };
    enum RenderMode { Billboard = 0, StretchedBillboard, HorizontalBillboard, VerticalBillboard };
    enum SortMode   { NoSort = 0, ByDistance, OldestOnTop, YoungestOnTop };
    enum PreviewMode{ PreviewOff = 0, PreviewWhenSelected, PreviewAlways };
    enum StopAction { StopNothing = 0, StopDisableBrick, StopDestroyBrick };
    enum SubEvent   { OnBirth = 0, OnDeath, OnCollision };

    // ---- Main (always on) ----
    struct MainModule {
        float duration = 5.0f;           // one cycle, seconds
        bool  looping = true;
        bool  prewarm = false;           // looping: start as if it had already run one cycle
        float startDelay = 0.0f;
        vec2  startLifetime { 3.0f, 3.0f };   // (min, max): a random value between; same = constant
        vec2  startSpeed { 3.0f, 3.0f };
        vec2  startSize { 0.4f, 0.4f };
        vec2  startRotation { 0.0f, 0.0f };   // degrees
        vec4  startColor { 1.0f };
        bool  randomColor = false;            // random between Start Color and Start Color 2
        vec4  startColor2 { 1.0f, 0.6f, 0.2f, 1.0f };
        float gravity = 0.0f;                 // 1 = normal gravity
        int   space = Local;                  // Local: particles move with the brick. World: they stay behind
        float simulationSpeed = 1.0f;
        int   maxParticles = 1000;
        bool  playOnStart = true;
        int   stopAction = StopNothing;       // when a non-looping system has finished
        int   preview = PreviewWhenSelected;  // in the editor (not playing)
        int   randomSeed = 0;                 // 0 = different every time
    } main;

    struct EmissionModule {
        bool  enabled = true;
        float rateOverTime = 10.0f;           // particles per second
        float rateOverDistance = 0.0f;        // particles per meter the brick moves (trails of smoke behind a rocket)
        struct Burst { float time = 0.0f; int count = 30; int cycles = 1; float interval = 0.5f; float probability = 1.0f; int fired = 0; };
        std::vector<Burst> bursts;
    } emission;

    struct ShapeModule {
        bool  enabled = true;
        int   type = Cone;
        float radius = 0.5f;
        float thickness = 1.0f;               // 0 = from the edge / surface only, 1 = from anywhere inside
        float angle = 20.0f;                  // cone: how much it spreads, degrees
        float arc = 360.0f;                   // cone / circle: part of the circle, degrees
        vec3  boxSize { 1.0f };
        vec3  position { 0.0f };              // offset from the brick
        vec3  rotation { 0.0f };              // degrees
        float randomizeDirection = 0.0f;      // 0 = shape's direction, 1 = completely random
    } shape;

    struct VelocityModule {
        bool  enabled = false;
        vec3  linear { 0.0f };                // added speed (m/s)
        int   space = Local;
        vec3  orbital { 0.0f };               // spin around the brick (turns per second around X, Y, Z)
        float radial = 0.0f;                  // away from (+) / towards (-) the center
        ParticleCurve speedMultiplier;        // all movement x this over the lifetime
    } velocity;

    struct LimitVelocityModule {
        bool  enabled = false;
        float speedLimit = 2.0f;
        float dampen = 0.5f;                  // how fast faster particles are slowed to the limit
        float drag = 0.0f;                    // air resistance (slows everything)
    } limitVelocity;

    struct InheritVelocityModule {
        bool  enabled = false;
        float multiplier = 1.0f;              // particles take this much of the brick's own movement
    } inheritVelocity;

    struct ForceModule {
        bool  enabled = false;
        vec3  force { 0.0f, 1.0f, 0.0f };     // acceleration (wind, buoyancy)
        int   space = World;
        vec3  randomForce { 0.0f };           // + a random amount up to this, per particle
    } force;

    struct ColorModule {
        bool  enabled = false;
        ParticleGradient gradient;            // x Start Color
    } colorOverLifetime;

    struct ColorBySpeedModule {
        bool  enabled = false;
        ParticleGradient gradient;
        vec2  speedRange { 0.0f, 5.0f };
    } colorBySpeed;

    struct SizeModule {
        bool  enabled = false;
        ParticleCurve curve;                  // x Start Size
    } sizeOverLifetime;

    struct SizeBySpeedModule {
        bool  enabled = false;
        ParticleCurve curve;
        vec2  speedRange { 0.0f, 5.0f };
    } sizeBySpeed;

    struct RotationModule {
        bool  enabled = false;
        vec2  angularVelocity { 45.0f, 45.0f };   // degrees per second (min, max); negative = the other way
        bool  randomDirection = false;            // half of them spin the other way
    } rotationOverLifetime;

    struct NoiseModule {
        bool  enabled = false;
        float strength = 1.0f;
        float frequency = 0.5f;               // bigger = smaller, busier swirls
        float scrollSpeed = 0.3f;             // how fast the swirls change
        int   octaves = 1;                    // 1-4: more = more detail
        ParticleCurve strengthOverLifetime;
    } noise;

    struct CollisionModule {
        bool  enabled = false;
        int   type = 0;                       // 0 = ground plane, 1 = world (colliders), 2 = both
        float planeHeight = 0.0f;             // world Y of the ground plane
        float bounce = 0.5f;
        float dampen = 0.1f;                  // speed lost along the surface
        float lifetimeLoss = 0.0f;            // part of the life lost on each hit (1 = dies on contact)
        float minKillSpeed = 0.0f;            // slower than this after a hit = dies
        float radiusScale = 0.5f;             // particle "ball" = size x this
    } collision;

    struct SubEmittersModule {
        bool  enabled = false;
        struct Link { int event = OnDeath; uint64_t target = 0; int count = 20; float probability = 1.0f; bool inheritColor = false; };
        std::vector<Link> links;              // target = another brick with a Particle System (usually a child)
    } subEmitters;

    struct TextureSheetModule {
        bool  enabled = false;
        int   tilesX = 2, tilesY = 2;         // columns, rows of frames in the texture
        int   mode = 0;                       // 0 = whole sheet, 1 = one row
        int   row = 0;
        bool  randomRow = true;
        float cycles = 1.0f;                  // times the animation plays over a particle's life (0 = no animation)
        bool  randomStartFrame = false;
    } textureSheet;

    struct LightsModule {
        bool  enabled = false;
        float ratio = 0.2f;                   // part of the particles that give light
        int   maxLights = 2;                  // the engine has 8 point/spot lights in total
        float range = 3.0f;
        float intensity = 1.5f;
        bool  useParticleColor = true;
        vec3  color { 1.0f, 0.7f, 0.3f };
        bool  fadeWithAlpha = true;
    } lights;

    struct TrailsModule {
        bool  enabled = false;
        float ratio = 1.0f;                   // part of the particles that leave a trail
        float lifetime = 0.3f;                // how long the trail lasts, as part of the particle's life
        float minVertexDistance = 0.1f;       // a new trail point every this many meters
        float width = 0.5f;                   // x the particle's size
        ParticleCurve widthOverTrail;         // head (t=0) -> tail (t=1)
        bool  inheritParticleColor = true;
        ParticleGradient colorOverTrail;      // head -> tail
        bool  dieWithParticles = true;
        int   textureMode = 0;                // 0 = stretch once along the trail, 1 = repeat every width
        std::string material;                 // empty = the particles' material
    } trails;

    // ---- Renderer (always on) ----
    struct RendererModule {
        std::string material;                 // .pmat / .mat; empty = soft white dots
        int   mode = Billboard;
        float lengthScale = 2.0f;             // stretched: length = size x this
        float speedScale = 0.1f;              // stretched: + speed x this
        int   sort = ByDistance;
        int   transparencyLayer = 0;
    } renderer;

    // ---- Control (also from scripts) ----
    void Play();                       // starts (or restarts after Stop)
    void Stop(bool clearParticles = false);   // stops making new ones; existing ones live out their life
    void Pause();
    void Clear();                      // removes every particle now
    void Restart();                    // Clear + Play
    void Emit(int count);              // this many right now, from the Shape
    void EmitAt(const vec3& worldPosition, int count, const vec4* color = nullptr);   // sub emitters use this
    void Simulate(float seconds);      // fast-forward

    bool IsPlaying() const  { return m_playing && !m_paused; }
    bool IsPaused() const   { return m_paused; }
    bool IsEmitting() const { return m_playing && !m_stoppedEmitting; }
    bool IsAlive() const    { return IsEmitting() || !m_particles.empty(); }
    int  ParticleCount() const { int n = 0; for (auto& p : m_particles) if (!p.dead) ++n; return n; }
    float Time() const      { return m_time; }

    // ---- Component / engine ----
    void Reflect(Reflector& r) override;
    void OnValidate() override;
    void Start() override;
    void Update(float dt) override;
    void Render(const RenderContext& ctx) override;
    bool IsTransparent() const override;
    int  TransparencyLayer() const override { return renderer.transparencyLayer; }
    void AddToLighting(LightEnvironment& env) override;
    void DrawGizmos(bool selected) override;
    ParticleSystem();

private:
    struct Particle {
        vec3  pos { 0.0f }, vel { 0.0f };
        float age = 0.0f, life = 1.0f, size = 1.0f, rotation = 0.0f, spin = 0.0f, random = 0.0f, sheetOffset = 0.0f;
        int   sheetRow = 0;
        vec4  color { 1.0f };
        vec3  extraForce { 0.0f };
        bool  hasTrail = false, hasLight = false, dead = false;   // dead = gone, its trail still fading
        std::vector<vec4> trail;                                  // xyz position, w = when it was added
    };
    void Step(float dt);
    void Spawn(int count, const vec3* worldAt, const vec4* color);
    void SampleShape(vec3& pos, vec3& dir);
    void FireSubEmitters(int event, const Particle& p);
    vec3 ToWorld(const vec3& p) const { return main.space == Local ? vec3(m_world * vec4(p, 1.0f)) : p; }
    vec3 DirToWorld(const vec3& v) const { return main.space == Local ? mat3(m_world) * v : v; }
    float Rand() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng); }
    float RandRange(const vec2& r) { return r.x + (r.y - r.x) * Rand(); }
    bool  WantsPreview() const;
    void  BuildGeometry(const RenderContext& ctx, bool trailsOnly, bool particlesOnly);
    void  Draw(const RenderContext& ctx, const std::string& materialFile);

    std::vector<Particle> m_particles;
    std::mt19937 m_rng;
    bool  m_playing = false, m_paused = false, m_stoppedEmitting = false, m_inPlayMode = false, m_previewing = false;
    float m_time = 0.0f, m_delayLeft = 0.0f, m_emitAccumulator = 0.0f, m_clock = 0.0f;
    mat4  m_world { 1.0f };
    vec3  m_lastWorldPos { 0.0f }, m_emitterVelocity { 0.0f };
    bool  m_haveLastPos = false;
    std::chrono::steady_clock::time_point m_lastPreviewTick;
    std::vector<float> m_vertices;
};

} // namespace BE
