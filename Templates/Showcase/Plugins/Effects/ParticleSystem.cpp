#include "Effects/ParticleSystem.h"
#include "Rendering/Material.h"
#include "Physics/Colliders.h"
#include "Graphics/Assets.h"
#include "Graphics/Shader.h"
#include "Graphics/GL.h"
#include "Graphics/DebugDraw.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace BE {

static const float kPi = 3.14159265f;

// ================================ Curve / gradient ================================
float ParticleCurve::Evaluate(float t) const
{
    t = std::clamp(t, 0.0f, 1.0f);
    switch (shape) {
    case Constant:       return from;
    case Linear:         return from + (to - from) * t;
    case EaseIn:         return from + (to - from) * t * t;
    case EaseOut:        return from + (to - from) * (1.0f - (1.0f - t) * (1.0f - t));
    case Smooth:         return from + (to - from) * t * t * (3.0f - 2.0f * t);
    case GrowThenShrink: return from + (to - from) * std::sin(t * kPi);
    case Custom: {
        if (points.empty()) return from;
        std::vector<vec2> k = points;
        std::sort(k.begin(), k.end(), [](const vec2& a, const vec2& b) { return a.x < b.x; });
        if (t <= k.front().x) return k.front().y;
        for (size_t i = 1; i < k.size(); ++i)
            if (t <= k[i].x) { float f = (t - k[i - 1].x) / std::max(1e-5f, k[i].x - k[i - 1].x); return k[i - 1].y + (k[i].y - k[i - 1].y) * f; }
        return k.back().y;
    }
    }
    return from;
}

void ParticleCurve::Reflect(Reflector& r, const std::string& n)
{
    bool all = r.IsLoading() || r.IsSaving();
    r.Enum((n + " Curve").c_str(), shape, { "Constant", "Linear (start -> end)", "Ease In (slow start)", "Ease Out (slow end)",
                                             "Smooth", "Grow then Shrink (start -> end -> start)", "Custom Points" });
    if (shape != Custom || all) r.Field((n + (shape == Constant ? " Value" : " Start")).c_str(), from);
    if ((shape != Constant && shape != Custom) || all) r.Field((n + " End").c_str(), to);
    if (shape == Custom || all) {
        size_t count = points.size();
        if (r.BeginList((n + " Points").c_str(), count)) {
            if (r.IsLoading()) points.resize(count);
            if (!r.IsLoading() && !r.IsSaving() && count != points.size()) points.resize(count, vec2(1.0f, from));
            for (size_t i = 0; i < points.size(); ++i)
                if (r.BeginElement(i, "time, value")) { r.Field("Point", points[i], Tooltip("x = time (0 born .. 1 dies), y = value")); r.EndElement(); }
            r.EndList();
        }
    }
}

vec4 ParticleGradient::Evaluate(float t) const
{
    if (keys.empty()) return vec4(1.0f);
    if (keys.size() == 1) return keys[0].color;
    t = std::clamp(t, 0.0f, 1.0f);
    // keys are kept sorted by OnValidate; still be safe with unsorted ones
    const Key* a = &keys.front();
    const Key* b = &keys.back();
    for (const Key& k : keys) {
        if (k.time <= t && k.time >= a->time) a = &k;
        if (k.time >= t && k.time <= b->time) b = &k;
    }
    if (t <= a->time || a == b) return a->color;
    float f = (t - a->time) / std::max(1e-5f, b->time - a->time);
    return glm::mix(a->color, b->color, std::clamp(f, 0.0f, 1.0f));
}

void ParticleGradient::Reflect(Reflector& r, const std::string& n)
{
    size_t count = keys.size();
    if (r.BeginList(n.c_str(), count)) {
        if (r.IsLoading()) keys.resize(count);
        if (!r.IsLoading() && !r.IsSaving() && count != keys.size()) {
            Key k; k.time = 1.0f; k.color = keys.empty() ? vec4(1.0f) : keys.back().color;
            keys.resize(count, k);
        }
        for (size_t i = 0; i < keys.size(); ++i) {
            char label[48];
            snprintf(label, sizeof(label), "at %.0f%%", keys[i].time * 100.0f);
            if (r.BeginElement(i, label)) {
                r.Field("Time", keys[i].time, Range(0.0f, 1.0f));
                r.Field("Color", keys[i].color, AsColor());
                r.EndElement();
            }
        }
        r.EndList();
    }
}

ParticleGradient ParticleGradient::Make(const vec4& a, const vec4& b)
{
    ParticleGradient g;
    g.keys = { { 0.0f, a }, { 1.0f, b } };
    return g;
}

// ================================ Noise ================================
static float Hash3(int x, int y, int z)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFF) / (float)0xFFFFFF * 2.0f - 1.0f;
}

static float ValueNoise(const vec3& p)
{
    vec3 f = glm::floor(p), t = p - f;
    t = t * t * (3.0f - 2.0f * t);
    int x = (int)f.x, y = (int)f.y, z = (int)f.z;
    float c000 = Hash3(x, y, z), c100 = Hash3(x + 1, y, z), c010 = Hash3(x, y + 1, z), c110 = Hash3(x + 1, y + 1, z);
    float c001 = Hash3(x, y, z + 1), c101 = Hash3(x + 1, y, z + 1), c011 = Hash3(x, y + 1, z + 1), c111 = Hash3(x + 1, y + 1, z + 1);
    float a = glm::mix(glm::mix(c000, c100, t.x), glm::mix(c010, c110, t.x), t.y);
    float b = glm::mix(glm::mix(c001, c101, t.x), glm::mix(c011, c111, t.x), t.y);
    return glm::mix(a, b, t.z);
}

static vec3 Noise3(vec3 p, int octaves)
{
    vec3 sum(0.0f);
    float amp = 1.0f, total = 0.0f;
    for (int o = 0; o < std::clamp(octaves, 1, 4); ++o) {
        sum += amp * vec3(ValueNoise(p), ValueNoise(p + vec3(31.4f, 7.1f, 19.7f)), ValueNoise(p + vec3(-11.3f, 43.7f, 5.9f)));
        total += amp;
        amp *= 0.5f;
        p *= 2.0f;
    }
    return sum / total;
}

// ================================ Setup ================================
ParticleSystem::ParticleSystem()
{
    colorOverLifetime.gradient = ParticleGradient::Make(vec4(1.0f), vec4(1.0f, 1.0f, 1.0f, 0.0f));   // fade out
    colorBySpeed.gradient = ParticleGradient::Make(vec4(1.0f), vec4(1.0f, 0.4f, 0.1f, 1.0f));
    sizeOverLifetime.curve.shape = ParticleCurve::Linear;  sizeOverLifetime.curve.from = 1.0f; sizeOverLifetime.curve.to = 0.0f;
    sizeBySpeed.curve.from = 1.0f; sizeBySpeed.curve.to = 2.0f;
    velocity.speedMultiplier.shape = ParticleCurve::Constant; velocity.speedMultiplier.from = 1.0f;
    noise.strengthOverLifetime.shape = ParticleCurve::Constant; noise.strengthOverLifetime.from = 1.0f;
    trails.widthOverTrail.from = 1.0f; trails.widthOverTrail.to = 0.0f;
    trails.colorOverTrail = ParticleGradient::Make(vec4(1.0f), vec4(1.0f, 1.0f, 1.0f, 0.0f));
    m_rng.seed(std::random_device{}());
}

void ParticleSystem::Reflect(Reflector& r)
{
    bool all = r.IsLoading() || r.IsSaving();
    const FieldOptions minMax = Tooltip("min, max: each particle gets a random value between them (same numbers = always that value)");

    if (r.Module("Main", nullptr)) {
        r.Field("Duration", main.duration, Tooltip("Length of one cycle in seconds"));
        r.Field("Looping", main.looping);
        if (main.looping || all) r.Field("Prewarm", main.prewarm, Tooltip("Start full, as if it had already been running"));
        r.Field("Start Delay", main.startDelay);
        r.Field("Start Lifetime", main.startLifetime, minMax);
        r.Field("Start Speed", main.startSpeed, minMax);
        r.Field("Start Size", main.startSize, minMax);
        r.Field("Start Rotation", main.startRotation, minMax);
        r.Field("Start Color", main.startColor, AsColor());
        r.Field("Random Between Two Colors", main.randomColor);
        if (main.randomColor || all) r.Field("Start Color 2", main.startColor2, AsColor());
        r.Field("Gravity", main.gravity, Tooltip("1 = falls like a real object, 0 = floats, negative = rises"));
        r.Enum("Simulation Space", main.space, { "Local (moves with the brick)", "World (left behind when the brick moves)" });
        r.Field("Simulation Speed", main.simulationSpeed, Range(0.0f, 4.0f));
        r.Field("Max Particles", main.maxParticles);
        r.Field("Play On Start", main.playOnStart);
        r.Enum("When Finished", main.stopAction, { "Nothing", "Disable the brick", "Destroy the brick" });
        r.Enum("Preview In Editor", main.preview, { "Off", "When selected", "Always" });
        r.Field("Random Seed", main.randomSeed, Tooltip("0 = different every time; any other number = the same pattern every time"));
        r.EndModule();
    }
    if (r.Module("Emission", &emission.enabled)) {
        r.Field("Rate Over Time", emission.rateOverTime, Tooltip("Particles per second"));
        r.Field("Rate Over Distance", emission.rateOverDistance, Tooltip("Particles per meter the brick moves"));
        size_t n = emission.bursts.size();
        if (r.BeginList("Bursts", n)) {
            if (n != emission.bursts.size()) emission.bursts.resize(n);
            for (size_t i = 0; i < emission.bursts.size(); ++i) {
                auto& b = emission.bursts[i];
                char label[64]; snprintf(label, sizeof(label), "%d at %.2fs", b.count, b.time);
                if (r.BeginElement(i, label)) {
                    r.Field("Time", b.time);
                    r.Field("Count", b.count);
                    r.Field("Cycles", b.cycles, Tooltip("How many times it repeats"));
                    r.Field("Interval", b.interval, Tooltip("Seconds between repeats"));
                    r.Field("Probability", b.probability, Range(0.0f, 1.0f));
                    r.EndElement();
                }
            }
            r.EndList();
        }
        r.EndModule();
    }
    if (r.Module("Shape", &shape.enabled)) {
        r.Enum("Shape Type", shape.type, { "Cone", "Sphere", "Hemisphere", "Box", "Circle", "Edge (line)", "Point (all directions)" });
        int t = shape.type;
        if (t != Box && t != Point) r.Field("Radius", shape.radius);
        if (t == Cone || t == Sphere || t == Hemisphere || t == Circle || all)
            r.Field("Radius Thickness", shape.thickness, Range(0.0f, 1.0f));
        if (t == Cone || all) r.Field("Angle", shape.angle, Range(0.0f, 90.0f));
        if (t == Cone || t == Circle || all) r.Field("Arc", shape.arc, Range(0.0f, 360.0f));
        if (t == Box || all) r.Field("Box Size", shape.boxSize);
        r.Field("Shape Position", shape.position);
        r.Field("Shape Rotation", shape.rotation);
        r.Field("Randomize Direction", shape.randomizeDirection, Range(0.0f, 1.0f));
        r.EndModule();
    }
    if (r.Module("Velocity over Lifetime", &velocity.enabled)) {
        r.Field("Linear Velocity", velocity.linear);
        r.Enum("Velocity Space", velocity.space, { "Local", "World" });
        r.Field("Orbital Velocity", velocity.orbital, Tooltip("Turns per second around the brick's X, Y, Z (a whirlpool / tornado)"));
        r.Field("Radial Velocity", velocity.radial, Tooltip("+ = away from the center, - = towards it"));
        velocity.speedMultiplier.Reflect(r, "Speed Multiplier");
        r.EndModule();
    }
    if (r.Module("Limit Velocity over Lifetime", &limitVelocity.enabled)) {
        r.Field("Speed Limit", limitVelocity.speedLimit);
        r.Field("Dampen", limitVelocity.dampen, Range(0.0f, 1.0f));
        r.Field("Drag", limitVelocity.drag, Tooltip("Air resistance: slows every particle down"));
        r.EndModule();
    }
    if (r.Module("Inherit Velocity", &inheritVelocity.enabled)) {
        r.Field("Inherit Multiplier", inheritVelocity.multiplier, Tooltip("Particles get this much of the brick's own speed when they're born"));
        r.EndModule();
    }
    if (r.Module("Force over Lifetime", &force.enabled)) {
        r.Field("Force", force.force, Tooltip("Acceleration, e.g. wind (1, 0, 0) or rising heat (0, 2, 0)"));
        r.Enum("Force Space", force.space, { "Local", "World" });
        r.Field("Random Force", force.randomForce, Tooltip("Each particle gets an extra random force up to this"));
        r.EndModule();
    }
    if (r.Module("Color over Lifetime", &colorOverLifetime.enabled)) {
        colorOverLifetime.gradient.Reflect(r, "Lifetime Colors");
        r.EndModule();
    }
    if (r.Module("Color by Speed", &colorBySpeed.enabled)) {
        colorBySpeed.gradient.Reflect(r, "Speed Colors");
        r.Field("Color Speed Range", colorBySpeed.speedRange, Tooltip("slowest, fastest (m/s)"));
        r.EndModule();
    }
    if (r.Module("Size over Lifetime", &sizeOverLifetime.enabled)) {
        sizeOverLifetime.curve.Reflect(r, "Size");
        r.EndModule();
    }
    if (r.Module("Size by Speed", &sizeBySpeed.enabled)) {
        sizeBySpeed.curve.Reflect(r, "Speed Size");
        r.Field("Size Speed Range", sizeBySpeed.speedRange, Tooltip("slowest, fastest (m/s)"));
        r.EndModule();
    }
    if (r.Module("Rotation over Lifetime", &rotationOverLifetime.enabled)) {
        r.Field("Angular Velocity", rotationOverLifetime.angularVelocity, Tooltip("degrees per second (min, max)"));
        r.Field("Random Spin Direction", rotationOverLifetime.randomDirection);
        r.EndModule();
    }
    if (r.Module("Noise", &noise.enabled)) {
        r.Field("Noise Strength", noise.strength);
        r.Field("Noise Frequency", noise.frequency);
        r.Field("Noise Scroll Speed", noise.scrollSpeed);
        r.Field("Noise Octaves", noise.octaves, Range(1.0f, 4.0f));
        noise.strengthOverLifetime.Reflect(r, "Noise Over Lifetime");
        r.EndModule();
    }
    if (r.Module("Collision", &collision.enabled)) {
        r.Enum("Collide With", collision.type, { "Ground plane", "World (colliders)", "Both" });
        if (collision.type != 1 || all) r.Field("Plane Height", collision.planeHeight, Tooltip("World Y of the ground plane"));
        r.Field("Bounce", collision.bounce, Range(0.0f, 1.0f));
        r.Field("Surface Dampen", collision.dampen, Range(0.0f, 1.0f));
        r.Field("Lifetime Loss", collision.lifetimeLoss, Range(0.0f, 1.0f));
        r.Field("Min Kill Speed", collision.minKillSpeed);
        r.Field("Radius Scale", collision.radiusScale, Range(0.0f, 2.0f));
        r.EndModule();
    }
    if (r.Module("Sub Emitters", &subEmitters.enabled)) {
        size_t n = subEmitters.links.size();
        if (r.BeginList("Sub Emitter List", n)) {
            if (n != subEmitters.links.size()) subEmitters.links.resize(n);
            for (size_t i = 0; i < subEmitters.links.size(); ++i) {
                auto& l = subEmitters.links[i];
                static const char* ev[] = { "on birth", "on death", "on collision" };
                if (r.BeginElement(i, ev[std::clamp(l.event, 0, 2)])) {
                    r.Enum("Event", l.event, { "Birth", "Death", "Collision" });
                    r.BrickRef("Particle System", l.target);
                    r.Field("Count", l.count);
                    r.Field("Probability", l.probability, Range(0.0f, 1.0f));
                    r.Field("Inherit Color", l.inheritColor);
                    r.EndElement();
                }
            }
            r.EndList();
        }
        if (!all) r.Info("Drag another brick with a Particle System here (usually a child). Turn its Emission off and Play On Start off: it only makes particles when this one tells it to.");
        r.EndModule();
    }
    if (r.Module("Texture Sheet Animation", &textureSheet.enabled)) {
        r.Field("Tiles X", textureSheet.tilesX);
        r.Field("Tiles Y", textureSheet.tilesY);
        r.Enum("Sheet Mode", textureSheet.mode, { "Whole Sheet", "Single Row" });
        if (textureSheet.mode == 1 || all) {
            r.Field("Random Row", textureSheet.randomRow);
            if (!textureSheet.randomRow || all) r.Field("Row", textureSheet.row);
        }
        r.Field("Cycles", textureSheet.cycles, Tooltip("Times the animation plays during a particle's life. 0 = a fixed frame"));
        r.Field("Random Start Frame", textureSheet.randomStartFrame);
        r.EndModule();
    }
    if (r.Module("Lights", &lights.enabled)) {
        r.Field("Light Ratio", lights.ratio, Range(0.0f, 1.0f));
        r.Field("Max Lights", lights.maxLights, Range(1.0f, 8.0f));
        r.Field("Light Range", lights.range);
        r.Field("Light Intensity", lights.intensity);
        r.Field("Use Particle Color", lights.useParticleColor);
        if (!lights.useParticleColor || all) r.Field("Light Color", lights.color, AsColor());
        r.Field("Fade With Alpha", lights.fadeWithAlpha);
        if (!all) r.Info("These are real point lights: the scene has 8 point/spot lights in total, so keep Max Lights small.");
        r.EndModule();
    }
    if (r.Module("Trails", &trails.enabled)) {
        r.Field("Trail Ratio", trails.ratio, Range(0.0f, 1.0f));
        r.Field("Trail Lifetime", trails.lifetime, Range(0.0f, 1.0f));
        r.Field("Min Vertex Distance", trails.minVertexDistance);
        r.Field("Trail Width", trails.width, Tooltip("x the particle's size"));
        trails.widthOverTrail.Reflect(r, "Trail Width");
        r.Field("Inherit Particle Color", trails.inheritParticleColor);
        trails.colorOverTrail.Reflect(r, "Trail Colors");
        r.Field("Die With Particles", trails.dieWithParticles);
        r.Enum("Trail Texture", trails.textureMode, { "Stretch", "Repeat" });
        r.Asset("Trail Material", trails.material, ".pmat;.mat");
        r.EndModule();
    }
    if (r.Module("Renderer", nullptr)) {
        r.Asset("Particle Material", renderer.material, ".pmat;.mat");
        r.Enum("Render Mode", renderer.mode, { "Billboard (faces the camera)", "Stretched Billboard (along its movement)",
                                                "Horizontal Billboard (flat on the ground)", "Vertical Billboard (upright)" });
        if (renderer.mode == StretchedBillboard || all) {
            r.Field("Length Scale", renderer.lengthScale);
            r.Field("Speed Scale", renderer.speedScale);
        }
        r.Enum("Sort", renderer.sort, { "None (fastest)", "By Distance", "Oldest on Top", "Youngest on Top" });
        r.Field("Particle Transparency Layer", renderer.transparencyLayer);
        if (!all && renderer.material.empty()) r.Info("No material: soft white dots. Make one with Project > Create > Particle Material.");
        r.EndModule();
    }
    if (!all) {
        char status[96];
        snprintf(status, sizeof(status), "%d particles%s", ParticleCount(), IsPlaying() ? "  -  playing" : m_paused ? "  -  paused" : "");
        r.Info(status);
        if (r.Button("Restart")) Restart();
    }
}

void ParticleSystem::OnValidate()
{
    main.duration = std::max(0.05f, main.duration);
    main.maxParticles = std::clamp(main.maxParticles, 1, 100000);
    main.startLifetime = glm::max(main.startLifetime, vec2(0.01f));
    textureSheet.tilesX = std::max(1, textureSheet.tilesX);
    textureSheet.tilesY = std::max(1, textureSheet.tilesY);
    trails.minVertexDistance = std::max(0.001f, trails.minVertexDistance);
    for (auto& b : emission.bursts) { b.cycles = std::max(1, b.cycles); b.interval = std::max(0.01f, b.interval); b.count = std::max(0, b.count); }
    for (ParticleGradient* g : { &colorOverLifetime.gradient, &colorBySpeed.gradient, &trails.colorOverTrail })
        std::sort(g->keys.begin(), g->keys.end(), [](const ParticleGradient::Key& a, const ParticleGradient::Key& b) { return a.time < b.time; });
}

// ================================ Control ================================
void ParticleSystem::Play()
{
    if (m_paused) { m_paused = false; return; }
    if (m_playing && !m_stoppedEmitting) return;
    if (main.randomSeed != 0) m_rng.seed((uint32_t)main.randomSeed);
    m_playing = true;
    m_stoppedEmitting = false;
    m_time = 0.0f;
    m_delayLeft = main.startDelay;
    m_emitAccumulator = 0.0f;
    m_haveLastPos = false;
    for (auto& b : emission.bursts) b.fired = 0;
    if (main.looping && main.prewarm) {
        m_delayLeft = 0.0f;
        for (float t = 0.0f; t < main.duration; t += 1.0f / 30.0f) Step(1.0f / 30.0f);
    }
}

void ParticleSystem::Stop(bool clearParticles)
{
    m_stoppedEmitting = true;
    m_paused = false;
    if (clearParticles) Clear();
}

void ParticleSystem::Pause()   { if (m_playing) m_paused = true; }
void ParticleSystem::Clear()   { m_particles.clear(); }
void ParticleSystem::Restart() { Clear(); m_playing = false; m_paused = false; Play(); }

void ParticleSystem::Emit(int count)
{
    if (GetBrick()) m_world = GetBrick()->WorldMatrix();
    Spawn(count, nullptr, nullptr);
}

void ParticleSystem::EmitAt(const vec3& worldPosition, int count, const vec4* color)
{
    if (GetBrick()) m_world = GetBrick()->WorldMatrix();
    Spawn(count, &worldPosition, color);
}

void ParticleSystem::Simulate(float seconds)
{
    for (float t = 0.0f; t < seconds; t += 1.0f / 30.0f) Step(std::min(1.0f / 30.0f, seconds - t));
}

void ParticleSystem::Start()
{
    m_inPlayMode = true;
    m_previewing = false;
    Clear();
    m_playing = false;
    m_paused = false;
    OnValidate();
    if (main.playOnStart) Play();
}

void ParticleSystem::Update(float dt)
{
    if (m_paused) return;
    Step(dt);
}

// ================================ Spawning ================================
void ParticleSystem::SampleShape(vec3& pos, vec3& dir)
{
    pos = vec3(0.0f);
    dir = vec3(0.0f, 1.0f, 0.0f);
    auto randomUnit = [&]() {
        float z = Rand() * 2.0f - 1.0f, a = Rand() * 2.0f * kPi, s = std::sqrt(std::max(0.0f, 1.0f - z * z));
        return vec3(s * std::cos(a), z, s * std::sin(a));
    };
    if (shape.enabled) {
        float th = std::clamp(shape.thickness, 0.0f, 1.0f);
        float arc = glm::radians(std::clamp(shape.arc, 0.0f, 360.0f));
        switch (shape.type) {
        case Cone: {
            float inner = 1.0f - th;
            float rr = std::sqrt(inner * inner + (1.0f - inner * inner) * Rand());           // evenly over the ring
            float r = shape.radius * rr, phi = Rand() * arc;
            float tilt = glm::radians(std::clamp(shape.angle, 0.0f, 90.0f)) * (shape.radius > 1e-4f ? rr : std::sqrt(Rand()));
            if (shape.radius <= 1e-4f) phi = Rand() * 2.0f * kPi;
            pos = vec3(r * std::cos(phi), 0.0f, r * std::sin(phi));
            dir = vec3(std::cos(phi) * std::sin(tilt), std::cos(tilt), std::sin(phi) * std::sin(tilt));
            break;
        }
        case Sphere: case Hemisphere: {
            dir = randomUnit();
            if (shape.type == Hemisphere) dir.y = std::fabs(dir.y);
            float inner = 1.0f - th;
            float r = shape.radius * std::cbrt(inner * inner * inner + (1.0f - inner * inner * inner) * Rand());
            pos = dir * r;
            break;
        }
        case Box:
            pos = (vec3(Rand(), Rand(), Rand()) - 0.5f) * shape.boxSize;
            break;
        case Circle: {
            float inner = 1.0f - th;
            float r = shape.radius * std::sqrt(inner * inner + (1.0f - inner * inner) * Rand()), phi = Rand() * arc;
            dir = vec3(std::cos(phi), 0.0f, std::sin(phi));
            pos = dir * r;
            break;
        }
        case Edge:
            pos = vec3((Rand() * 2.0f - 1.0f) * shape.radius, 0.0f, 0.0f);
            break;
        case Point:
            dir = randomUnit();
            break;
        }
        if (shape.randomizeDirection > 0.0f) {
            vec3 m = glm::mix(dir, randomUnit(), std::clamp(shape.randomizeDirection, 0.0f, 1.0f));
            if (glm::length(m) > 1e-4f) dir = glm::normalize(m);
        }
        if (shape.rotation != vec3(0.0f)) {
            mat4 rot = glm::toMat4(EulerToQuat(shape.rotation));     // same rotation order as a brick
            pos = vec3(rot * vec4(pos, 1.0f));
            dir = vec3(rot * vec4(dir, 0.0f));
        }
        pos += shape.position;
    }
}

void ParticleSystem::Spawn(int count, const vec3* worldAt, const vec4* color)
{
    mat3 rot = mat3(m_world);
    for (int c = 0; c < 3; ++c) if (glm::length(rot[c]) > 1e-6f) rot[c] = glm::normalize(rot[c]);
    mat4 invWorld = glm::inverse(m_world);
    for (int i = 0; i < count; ++i) {
        if ((int)m_particles.size() >= main.maxParticles) {
            // a full system: reuse a fading trail if there is one, otherwise stop
            auto it = std::find_if(m_particles.begin(), m_particles.end(), [](const Particle& p) { return p.dead; });
            if (it == m_particles.end()) return;
            m_particles.erase(it);
        }
        vec3 pos, dir;
        SampleShape(pos, dir);
        Particle p;
        if (worldAt) {                                    // sub emitter: the shape around a point in the world
            vec3 wp = *worldAt + rot * pos;
            vec3 wd = rot * dir;
            p.pos = main.space == Local ? vec3(invWorld * vec4(wp, 1.0f)) : wp;
            dir = main.space == Local ? glm::normalize(mat3(invWorld) * wd) : wd;
        } else if (main.space == World) {
            p.pos = vec3(m_world * vec4(pos, 1.0f));
            dir = glm::normalize(rot * dir);
        } else {
            p.pos = pos;
        }
        p.vel = dir * RandRange(main.startSpeed);
        if (inheritVelocity.enabled) {
            vec3 v = m_emitterVelocity * inheritVelocity.multiplier;
            p.vel += main.space == Local ? mat3(invWorld) * v : v;
        }
        p.life = std::max(0.01f, RandRange(main.startLifetime));
        p.size = std::max(0.0f, RandRange(main.startSize));
        p.rotation = glm::radians(RandRange(main.startRotation));
        p.random = Rand();
        p.color = color ? *color : main.randomColor ? glm::mix(main.startColor, main.startColor2, Rand()) : main.startColor;
        if (rotationOverLifetime.enabled) {
            p.spin = glm::radians(RandRange(rotationOverLifetime.angularVelocity));
            if (rotationOverLifetime.randomDirection && Rand() < 0.5f) p.spin = -p.spin;
        }
        if (force.enabled) p.extraForce = (vec3(Rand(), Rand(), Rand()) * 2.0f - 1.0f) * force.randomForce;
        if (textureSheet.enabled) {
            p.sheetOffset = textureSheet.randomStartFrame ? Rand() : 0.0f;
            p.sheetRow = textureSheet.randomRow ? (int)(Rand() * (float)textureSheet.tilesY) : textureSheet.row;
        }
        p.hasTrail = trails.enabled && Rand() < trails.ratio;
        p.hasLight = lights.enabled && Rand() < lights.ratio;
        if (p.hasTrail) p.trail.push_back(vec4(p.pos, m_clock));
        m_particles.push_back(std::move(p));
        if (subEmitters.enabled) FireSubEmitters(OnBirth, m_particles.back());
    }
}

void ParticleSystem::FireSubEmitters(int event, const Particle& p)
{
    Scene* scene = GetScene();
    if (!scene) return;
    for (const auto& l : subEmitters.links) {
        if (l.event != event || l.target == 0 || Rand() > l.probability) continue;
        Brick* b = scene->Find(l.target);
        ParticleSystem* target = b ? b->GetComponent<ParticleSystem>() : nullptr;
        if (!target || target == this) continue;
        vec4 c = p.color;
        if (colorOverLifetime.enabled) c *= colorOverLifetime.gradient.Evaluate(p.age / p.life);
        target->EmitAt(ToWorld(p.pos), l.count, l.inheritColor ? &c : nullptr);
    }
}

// ================================ Simulation ================================
struct CollisionShape { WorldShape s; };

static bool SegmentHit(const vec3& a, const vec3& b, float radius, const std::vector<WorldShape>& shapes, vec3& point, vec3& normal)
{
    vec3 d = b - a;
    float len = glm::length(d);
    if (len < 1e-6f) return false;
    d /= len;
    float best = len + radius;
    bool hit = false;
    for (const WorldShape& s : shapes) {
        if (s.kind == WorldShape::Sphere) {
            float R = s.radius + radius;
            vec3 oc = a - s.center;
            float bq = glm::dot(oc, d), cq = glm::dot(oc, oc) - R * R;
            if (cq < 0.0f) continue;                                    // started inside: ignore
            float disc = bq * bq - cq;
            if (disc < 0.0f) continue;
            float t = -bq - std::sqrt(disc);
            if (t >= 0.0f && t < best) { best = t; point = a + d * t; normal = glm::normalize(point - s.center); hit = true; }
        } else {
            vec3 mn = s.min - vec3(radius), mx = s.max + vec3(radius);
            if (glm::all(glm::greaterThan(a, mn)) && glm::all(glm::lessThan(a, mx))) continue;
            float tmin = 0.0f, tmax = best;
            int axis = -1; float sign = 0.0f;
            bool ok = true;
            for (int i = 0; i < 3 && ok; ++i) {
                if (std::fabs(d[i]) < 1e-8f) { if (a[i] < mn[i] || a[i] > mx[i]) ok = false; continue; }
                float inv = 1.0f / d[i];
                float t1 = (mn[i] - a[i]) * inv, t2 = (mx[i] - a[i]) * inv;
                float sgn = -1.0f;
                if (t1 > t2) { std::swap(t1, t2); sgn = 1.0f; }
                if (t1 > tmin) { tmin = t1; axis = i; sign = sgn; }
                tmax = std::min(tmax, t2);
                if (tmin > tmax) ok = false;
            }
            if (ok && axis >= 0 && tmin < best) {
                best = tmin; point = a + d * tmin; normal = vec3(0.0f); normal[axis] = sign; hit = true;
            }
        }
    }
    return hit;
}

void ParticleSystem::Step(float dt)
{
    if (!GetBrick() || dt <= 0.0f) return;
    dt *= std::max(0.0f, main.simulationSpeed);
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.25f);
    m_clock += dt;
    m_world = GetBrick()->WorldMatrix();
    vec3 worldPos = vec3(m_world[3]);
    float moved = 0.0f;
    if (m_haveLastPos) { moved = glm::length(worldPos - m_lastWorldPos); m_emitterVelocity = (worldPos - m_lastWorldPos) / dt; }
    else m_emitterVelocity = vec3(0.0f);
    m_lastWorldPos = worldPos;
    m_haveLastPos = true;

    // ---- emit ----
    if (m_playing && !m_stoppedEmitting) {
        if (m_delayLeft > 0.0f) m_delayLeft -= dt;
        else {
            float before = m_time;
            m_time += dt;
            if (emission.enabled) {
                m_emitAccumulator += emission.rateOverTime * dt + emission.rateOverDistance * moved;
                int n = (int)m_emitAccumulator;
                m_emitAccumulator -= (float)n;
                if (n > 0) Spawn(n, nullptr, nullptr);
                for (auto& b : emission.bursts)
                    while (b.fired < b.cycles && m_time >= b.time + (float)b.fired * b.interval) {
                        ++b.fired;
                        if (Rand() <= b.probability) Spawn(b.count, nullptr, nullptr);
                    }
            }
            (void)before;
            if (m_time >= main.duration) {
                if (main.looping) {
                    m_time = std::fmod(m_time, main.duration);
                    for (auto& b : emission.bursts) b.fired = 0;
                } else {
                    m_stoppedEmitting = true;
                }
            }
        }
    }

    // ---- move ----
    mat3 toLocal = glm::inverse(mat3(m_world));
    vec3 gravity = vec3(0.0f, -9.81f * main.gravity, 0.0f);
    if (main.space == Local) gravity = toLocal * gravity;
    vec3 forceVec = force.enabled ? (force.space == main.space ? force.force : main.space == Local ? toLocal * force.force : mat3(m_world) * force.force) : vec3(0.0f);
    vec3 linearVel = velocity.enabled ? (velocity.space == main.space ? velocity.linear : main.space == Local ? toLocal * velocity.linear : mat3(m_world) * velocity.linear) : vec3(0.0f);
    vec3 center = main.space == Local ? vec3(0.0f) : worldPos;
    std::vector<WorldShape> shapes;
    if (collision.enabled && collision.type != 0)
        if (Scene* s = GetScene())
            for (Brick* b : s->AllBricks())
                if (b->IsActiveInHierarchy())
                    for (Collider* c : b->GetComponents<Collider>())
                        if (c->enabled && !c->isTrigger) shapes.push_back(c->GetWorldShape());
    float scale = (glm::length(m_world[0]) + glm::length(m_world[1]) + glm::length(m_world[2])) / 3.0f;

    for (size_t i = 0; i < m_particles.size();) {
        Particle& p = m_particles[i];
        if (p.dead) {                                     // only its trail is left: let it fade
            while (!p.trail.empty() && m_clock - p.trail.front().w > trails.lifetime * p.life) p.trail.erase(p.trail.begin());
            if (p.trail.empty()) { m_particles[i] = std::move(m_particles.back()); m_particles.pop_back(); continue; }
            ++i;
            continue;
        }
        p.age += dt;
        if (p.age >= p.life) {
            if (subEmitters.enabled) FireSubEmitters(OnDeath, p);
            if (p.hasTrail && !trails.dieWithParticles && p.trail.size() > 1) { p.dead = true; ++i; continue; }
            m_particles[i] = std::move(m_particles.back());
            m_particles.pop_back();
            continue;
        }
        float t = p.age / p.life;
        p.vel += (gravity + forceVec + p.extraForce * (force.enabled ? 1.0f : 0.0f)) * dt;
        if (limitVelocity.enabled) {
            float speed = glm::length(p.vel);
            if (speed > limitVelocity.speedLimit && speed > 1e-5f) {
                float k = 1.0f - std::pow(1.0f - std::clamp(limitVelocity.dampen, 0.0f, 1.0f), dt * 30.0f);
                p.vel = glm::mix(p.vel, p.vel * (limitVelocity.speedLimit / speed), k);
            }
            if (limitVelocity.drag > 0.0f) p.vel *= std::exp(-limitVelocity.drag * dt);
        }
        vec3 move = p.vel;
        if (velocity.enabled) {
            vec3 rel = p.pos - center;
            move += linearVel;
            if (velocity.orbital != vec3(0.0f)) move += glm::cross(velocity.orbital * (2.0f * kPi), rel);
            if (velocity.radial != 0.0f && glm::length(rel) > 1e-4f) move += glm::normalize(rel) * velocity.radial;
            move *= velocity.speedMultiplier.Evaluate(t);
        }
        if (noise.enabled) {
            vec3 sample = p.pos * noise.frequency + vec3(0.0f, m_clock * noise.scrollSpeed, p.random * 100.0f);
            move += Noise3(sample, noise.octaves) * (noise.strength * noise.strengthOverLifetime.Evaluate(t));
        }
        vec3 oldPos = p.pos;
        p.pos += move * dt;
        p.rotation += p.spin * dt;

        if (collision.enabled) {
            float radius = p.size * scale * 0.5f * collision.radiusScale;
            vec3 a = ToWorld(oldPos), b = ToWorld(p.pos);
            vec3 hitPoint(0.0f), normal(0.0f);
            bool hit = false;
            if (collision.type != 1 && b.y - radius < collision.planeHeight && a.y - radius >= collision.planeHeight - 0.05f) {
                float denom = a.y - b.y;
                float f = denom > 1e-6f ? std::clamp((a.y - radius - collision.planeHeight) / denom, 0.0f, 1.0f) : 0.0f;
                hitPoint = glm::mix(a, b, f); normal = vec3(0.0f, 1.0f, 0.0f); hit = true;
            }
            vec3 hp2, n2;
            if (collision.type != 0 && SegmentHit(a, b, radius, shapes, hp2, n2)) {
                if (!hit || glm::length(hp2 - a) < glm::length(hitPoint - a)) { hitPoint = hp2; normal = n2; }
                hit = true;
            }
            if (hit) {
                vec3 wv = DirToWorld(p.vel);
                vec3 vn = glm::dot(wv, normal) * normal, vt = wv - vn;
                wv = vt * (1.0f - collision.dampen) - vn * collision.bounce;
                vec3 wp = hitPoint + normal * 0.002f;
                p.pos = main.space == Local ? vec3(glm::inverse(m_world) * vec4(wp, 1.0f)) : wp;
                p.vel = main.space == Local ? toLocal * wv : wv;
                p.age += collision.lifetimeLoss * p.life;
                if (subEmitters.enabled) FireSubEmitters(OnCollision, p);
                if (glm::length(wv) < collision.minKillSpeed) p.age = p.life;
            }
        }

        if (p.hasTrail) {
            if (p.trail.empty() || glm::length(vec3(p.trail.back()) - p.pos) >= trails.minVertexDistance) p.trail.push_back(vec4(p.pos, m_clock));
            while (p.trail.size() > 1 && m_clock - p.trail.front().w > trails.lifetime * p.life) p.trail.erase(p.trail.begin());
            if (p.trail.size() > 256) p.trail.erase(p.trail.begin());
        }
        ++i;
    }

    // ---- finished? ----
    if (m_playing && m_stoppedEmitting && m_particles.empty() && !main.looping && GetScene() && GetScene()->IsPlaying()) {
        m_playing = false;
        if (main.stopAction == StopDisableBrick) GetBrick()->active = false;
        else if (main.stopAction == StopDestroyBrick) GetBrick()->Destroy();
    }
}

// ================================ Editor preview ================================
bool ParticleSystem::WantsPreview() const
{
    if (main.preview == PreviewAlways) return true;
    if (main.preview == PreviewOff) return false;
    const Brick* sel = EditorSelection();
    if (!sel) return false;
    for (const Brick* b = GetBrick(); b; b = b->GetParent()) if (b == sel) return true;   // this brick or a parent
    for (const Brick* b = sel; b; b = b->GetParent()) if (b == GetBrick()) return true;   // one of its children
    return false;
}

// ================================ Drawing ================================
static unsigned int s_vao = 0, s_vbo = 0;
static size_t s_vboBytes = 0;
static const int kFloatsPerVertex = 11;   // position 3, color 4, uv 2, data 2

static const Material* DefaultParticleMaterial()
{
    static Material m;
    static bool init = false;
    if (!init) { init = true; m.shaderPath = "Shaders/Particles/Unlit.glsl"; m.blendMode = Material::Transparent; }
    return &m;
}

static const Material* ResolveMaterial(const std::string& file)
{
    if (!file.empty()) if (const Material* m = MaterialFiles::Get(file)) return m->Resolved();
    return DefaultParticleMaterial();
}

bool ParticleSystem::IsTransparent() const
{
    return ResolveMaterial(renderer.material)->blendMode >= Material::Transparent;
}

void ParticleSystem::BuildGeometry(const RenderContext& ctx, bool trailsOnly, bool particlesOnly)
{
    m_vertices.clear();
    const mat4& V = ctx.view.view;
    vec3 camRight(V[0][0], V[1][0], V[2][0]), camUp(V[0][1], V[1][1], V[2][1]), camBack(V[0][2], V[1][2], V[2][2]);
    vec3 camPos = ctx.view.cameraPosition;
    float scale = (glm::length(m_world[0]) + glm::length(m_world[1]) + glm::length(m_world[2])) / 3.0f;
    auto push = [&](const vec3& p, const vec4& c, float u, float v, float age, float rnd) {
        float f[kFloatsPerVertex] = { p.x, p.y, p.z, c.r, c.g, c.b, c.a, u, v, age, rnd };
        m_vertices.insert(m_vertices.end(), f, f + kFloatsPerVertex);
    };
    auto quad = [&](const vec3 c[4], const vec4& col, const vec4& uv, float age, float rnd) {
        // c: bottom-left, bottom-right, top-right, top-left;  uv: (u0, v0, u1, v1)
        push(c[0], col, uv.x, uv.y, age, rnd); push(c[1], col, uv.z, uv.y, age, rnd); push(c[2], col, uv.z, uv.w, age, rnd);
        push(c[0], col, uv.x, uv.y, age, rnd); push(c[2], col, uv.z, uv.w, age, rnd); push(c[3], col, uv.x, uv.w, age, rnd);
    };

    // order: back to front etc.
    std::vector<size_t> order(m_particles.size());
    std::iota(order.begin(), order.end(), 0);
    std::vector<vec3> world(m_particles.size());
    for (size_t i = 0; i < m_particles.size(); ++i) world[i] = ToWorld(m_particles[i].pos);
    if (renderer.sort == ByDistance) {
        std::vector<float> d(m_particles.size());
        for (size_t i = 0; i < d.size(); ++i) d[i] = glm::dot(world[i] - camPos, world[i] - camPos);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return d[a] > d[b]; });
    } else if (renderer.sort == OldestOnTop) {
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m_particles[a].age < m_particles[b].age; });
    } else if (renderer.sort == YoungestOnTop) {
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m_particles[a].age > m_particles[b].age; });
    }

    auto particleColor = [&](const Particle& p, float t, float speed) {
        vec4 c = p.color;
        if (colorOverLifetime.enabled) c *= colorOverLifetime.gradient.Evaluate(t);
        if (colorBySpeed.enabled) {
            float s = (speed - colorBySpeed.speedRange.x) / std::max(1e-4f, colorBySpeed.speedRange.y - colorBySpeed.speedRange.x);
            c *= colorBySpeed.gradient.Evaluate(s);
        }
        return c;
    };
    auto particleSize = [&](const Particle& p, float t, float speed) {
        float s = p.size * scale;
        if (sizeOverLifetime.enabled) s *= sizeOverLifetime.curve.Evaluate(t);
        if (sizeBySpeed.enabled) {
            float k = (speed - sizeBySpeed.speedRange.x) / std::max(1e-4f, sizeBySpeed.speedRange.y - sizeBySpeed.speedRange.x);
            s *= sizeBySpeed.curve.Evaluate(k);
        }
        return std::max(0.0f, s);
    };

    // ---- trails (drawn first, under the particles) ----
    if (trails.enabled && !particlesOnly) {
        for (size_t oi : order) {
            const Particle& p = m_particles[oi];
            if (!p.hasTrail || p.trail.size() < 1) continue;
            std::vector<vec3> pts;
            pts.reserve(p.trail.size() + 1);
            for (const vec4& q : p.trail) pts.push_back(ToWorld(vec3(q)));
            if (!p.dead) pts.push_back(world[oi]);                     // the head follows the particle exactly
            if (pts.size() < 2) continue;
            float t = std::min(1.0f, p.age / p.life);
            float speed = glm::length(DirToWorld(p.vel));
            vec4 headColor = trails.inheritParticleColor ? particleColor(p, t, speed) : vec4(1.0f);
            float baseWidth = particleSize(p, p.dead ? 1.0f : t, speed) * trails.width;
            if (p.dead) baseWidth = p.size * scale * trails.width * (sizeOverLifetime.enabled ? sizeOverLifetime.curve.Evaluate(1.0f) : 1.0f);
            float total = 0.0f;
            for (size_t k = 1; k < pts.size(); ++k) total += glm::length(pts[k] - pts[k - 1]);
            float run = 0.0f;
            vec3 prevL(0.0f), prevR(0.0f);
            float prevU = 0.0f;
            vec4 prevC(0.0f);
            for (size_t k = pts.size(); k-- > 0;) {                       // head (newest) -> tail
                size_t n = pts.size() - 1 - k;                            // 0 at the head
                if (n > 0) run += glm::length(pts[k + 1] - pts[k]);
                float along = total > 1e-5f ? run / total : 0.0f;         // 0 head .. 1 tail
                vec3 dir = k + 1 < pts.size() ? pts[k + 1] - pts[k] : pts[k] - pts[k - 1];
                if (glm::length(dir) < 1e-6f) dir = camUp;
                vec3 toCam = camPos - pts[k];
                vec3 side = glm::cross(glm::normalize(dir), glm::length(toCam) > 1e-5f ? glm::normalize(toCam) : camBack);
                if (glm::length(side) < 1e-5f) side = camRight;
                side = glm::normalize(side) * (baseWidth * 0.5f * std::max(0.0f, trails.widthOverTrail.Evaluate(along)));
                vec4 c = headColor * trails.colorOverTrail.Evaluate(along);
                float u = trails.textureMode == 0 ? along : run / std::max(1e-3f, baseWidth);
                vec3 L = pts[k] - side, R = pts[k] + side;
                if (n > 0) {
                    push(prevL, prevC, prevU, 0.0f, t, p.random); push(prevR, prevC, prevU, 1.0f, t, p.random); push(R, c, u, 1.0f, t, p.random);
                    push(prevL, prevC, prevU, 0.0f, t, p.random); push(R, c, u, 1.0f, t, p.random); push(L, c, u, 0.0f, t, p.random);
                }
                prevL = L; prevR = R; prevU = u; prevC = c;
            }
        }
    }
    if (trailsOnly) return;

    // ---- particles ----
    int frames = textureSheet.enabled ? (textureSheet.mode == 0 ? textureSheet.tilesX * textureSheet.tilesY : textureSheet.tilesX) : 1;
    for (size_t oi : order) {
        const Particle& p = m_particles[oi];
        if (p.dead) continue;
        float t = p.age / p.life;
        vec3 wv = DirToWorld(p.vel);
        float speed = glm::length(wv);
        vec4 col = particleColor(p, t, speed);
        float size = particleSize(p, t, speed);
        if (size <= 0.0f || col.a <= 0.001f) continue;
        vec4 uv(0.0f, 0.0f, 1.0f, 1.0f);
        if (textureSheet.enabled) {
            int frame = (int)std::floor((t * textureSheet.cycles + p.sheetOffset) * (float)frames);
            frame = ((frame % frames) + frames) % frames;
            int cx = frame % textureSheet.tilesX;
            int cy = textureSheet.mode == 0 ? frame / textureSheet.tilesX : std::clamp(p.sheetRow, 0, textureSheet.tilesY - 1);
            float w = 1.0f / (float)textureSheet.tilesX, h = 1.0f / (float)textureSheet.tilesY;
            float v0 = 1.0f - (float)(cy + 1) * h;                  // row 0 = top of the image
            uv = vec4(cx * w, v0, (cx + 1) * w, v0 + h);
        }
        vec3 c = world[oi];
        float hs = size * 0.5f;
        vec3 right, up;
        if (renderer.mode == HorizontalBillboard) { right = vec3(1, 0, 0); up = vec3(0, 0, -1); }
        else if (renderer.mode == VerticalBillboard) {
            vec3 toCam = camPos - c; toCam.y = 0.0f;
            right = glm::length(toCam) > 1e-5f ? glm::normalize(glm::cross(vec3(0, 1, 0), toCam)) : camRight;
            up = vec3(0, 1, 0);
        } else { right = camRight; up = camUp; }
        vec3 corners[4];
        if (renderer.mode == StretchedBillboard && speed > 1e-4f) {
            vec3 dir = wv / speed;
            vec3 toCam = camPos - c;
            vec3 side = glm::cross(dir, glm::length(toCam) > 1e-5f ? glm::normalize(toCam) : camBack);
            side = glm::length(side) > 1e-5f ? glm::normalize(side) * hs : camRight * hs;
            float len = size * renderer.lengthScale + speed * renderer.speedScale;
            vec3 head = c, tail = c - dir * len;
            corners[0] = tail - side; corners[1] = tail + side; corners[2] = head + side; corners[3] = head - side;
        } else {
            if (p.rotation != 0.0f) {
                float cs = std::cos(p.rotation), sn = std::sin(p.rotation);
                vec3 r2 = right * cs + up * sn, u2 = up * cs - right * sn;
                right = r2; up = u2;
            }
            corners[0] = c - right * hs - up * hs; corners[1] = c + right * hs - up * hs;
            corners[2] = c + right * hs + up * hs; corners[3] = c - right * hs + up * hs;
        }
        quad(corners, col, uv, t, p.random);
    }
}

void ParticleSystem::Draw(const RenderContext& ctx, const std::string& materialFile)
{
    if (m_vertices.empty()) return;
    const Material* mat = ResolveMaterial(materialFile);
    Shader* shader = Assets::GetShader(mat->shaderPath.empty() ? "Shaders/Particles/Unlit.glsl" : mat->shaderPath, false);
    if (!shader) return;
    if (!s_vao) {
        glGenVertexArrays(1, &s_vao);
        glGenBuffers(1, &s_vbo);
        glBindVertexArray(s_vao);
        glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
        const GLsizei stride = kFloatsPerVertex * sizeof(float);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(7 * sizeof(float)));
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, stride, (void*)(9 * sizeof(float)));
        glBindVertexArray(0);
    }
    shader->Bind();
    Material::Apply(mat, shader);
    ApplyEngineUniforms(shader, ctx, mat4(1.0f));
    Material::SetBlendState(mat->blendMode);
    bool solid = mat->blendMode < Material::Transparent;
    glDepthMask(solid ? GL_TRUE : GL_FALSE);
    glDisable(GL_CULL_FACE);

    glBindVertexArray(s_vao);
    glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
    size_t bytes = m_vertices.size() * sizeof(float);
    if (bytes > s_vboBytes) { s_vboBytes = std::max(bytes, s_vboBytes * 2); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s_vboBytes, nullptr, GL_DYNAMIC_DRAW); }
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, m_vertices.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(m_vertices.size() / kFloatsPerVertex));
    glBindVertexArray(0);

    glEnable(GL_CULL_FACE);
    if (solid) glDepthMask(GL_FALSE);         // the transparent pass draws without writing depth
}

void ParticleSystem::Render(const RenderContext& ctx)
{
    if (!GetBrick()) return;
    // In the editor (not playing): play while selected, in real time
    bool playing = GetScene() && GetScene()->IsPlaying();
    if (!playing) {
        auto now = std::chrono::steady_clock::now();
        if (WantsPreview()) {
            if (!m_previewing) {                                   // like pressing Play: only if it plays on start
                m_previewing = true; m_lastPreviewTick = now; OnValidate();
                Clear(); m_playing = false; m_paused = false;
                if (main.playOnStart) Play();
            }
            float dt = std::chrono::duration<float>(now - m_lastPreviewTick).count();
            if (dt > 0.001f) { m_lastPreviewTick = now; Step(std::min(dt, 0.1f)); }
            if (main.playOnStart && !main.looping && !IsAlive()) Restart();   // keep showing one-shot effects
        } else if (m_previewing) {
            m_previewing = false;
            Clear();
            m_playing = false;
        }
    }
    if (m_particles.empty()) return;
    m_world = GetBrick()->WorldMatrix();
    bool separateTrails = trails.enabled && !trails.material.empty() && trails.material != renderer.material;
    if (separateTrails) {
        BuildGeometry(ctx, true, false);
        Draw(ctx, trails.material);
        BuildGeometry(ctx, false, true);
    } else {
        BuildGeometry(ctx, false, false);
    }
    Draw(ctx, renderer.material);
}

void ParticleSystem::AddToLighting(LightEnvironment& env)
{
    if (!lights.enabled || m_particles.empty() || !GetBrick()) return;
    int added = 0;
    for (const Particle& p : m_particles) {
        if (added >= lights.maxLights || env.pointCount >= LightEnvironment::MaxPointLights) break;
        if (!p.hasLight || p.dead) continue;
        float t = p.age / p.life;
        vec4 c = p.color;
        if (colorOverLifetime.enabled) c *= colorOverLifetime.gradient.Evaluate(t);
        vec3 color = lights.useParticleColor ? vec3(c) : lights.color;
        float k = lights.fadeWithAlpha ? c.a : 1.0f;
        int i = env.pointCount++;
        env.pointPos[i] = ToWorld(p.pos);
        env.pointColor[i] = color * lights.intensity * k;
        env.pointRange[i] = lights.range;
        env.pointDir[i] = vec3(0.0f, -1.0f, 0.0f);
        env.pointCone[i] = vec2(-2.0f, -1.0f);
        ++added;
    }
}

void ParticleSystem::DrawGizmos(bool selected)
{
    if (!selected || !GetBrick() || !shape.enabled) return;
    mat4 W = GetBrick()->WorldMatrix();
    if (shape.rotation != vec3(0.0f) || shape.position != vec3(0.0f))
        W = W * glm::translate(mat4(1.0f), shape.position) *
            glm::toMat4(EulerToQuat(shape.rotation));
    vec4 col(0.4f, 0.8f, 1.0f, 0.9f);
    auto P = [&](const vec3& p) { return vec3(W * vec4(p, 1.0f)); };
    auto circle = [&](float r, float y, float arcDeg) {
        const int segs = 40;
        float arc = glm::radians(std::clamp(arcDeg, 0.0f, 360.0f));
        for (int k = 0; k < segs; ++k) {
            float a0 = arc * k / segs, a1 = arc * (k + 1) / segs;
            DebugDraw::Line(P(vec3(r * std::cos(a0), y, r * std::sin(a0))), P(vec3(r * std::cos(a1), y, r * std::sin(a1))), col);
        }
    };
    switch (shape.type) {
    case Cone: {
        float len = 1.5f;
        float top = shape.radius + len * std::tan(glm::radians(std::clamp(shape.angle, 0.0f, 89.0f)));
        circle(shape.radius, 0.0f, shape.arc);
        circle(top, len, shape.arc);
        for (int k = 0; k < 4; ++k) {
            float a = glm::radians(std::clamp(shape.arc, 0.0f, 360.0f)) * k / 4.0f;
            DebugDraw::Line(P(vec3(shape.radius * std::cos(a), 0, shape.radius * std::sin(a))), P(vec3(top * std::cos(a), len, top * std::sin(a))), col);
        }
        break;
    }
    case Sphere: case Hemisphere:
        circle(shape.radius, 0.0f, 360.0f);
        for (int k = 0; k < 2; ++k) {
            const int segs = 40;
            float from = shape.type == Hemisphere ? 0.0f : -kPi * 0.5f;
            for (int s = 0; s < segs; ++s) {
                float a0 = from + (kPi * 0.5f - from) * s / segs, a1 = from + (kPi * 0.5f - from) * (s + 1) / segs;
                vec3 p0 = k == 0 ? vec3(std::cos(a0), std::sin(a0), 0) : vec3(0, std::sin(a0), std::cos(a0));
                vec3 p1 = k == 0 ? vec3(std::cos(a1), std::sin(a1), 0) : vec3(0, std::sin(a1), std::cos(a1));
                DebugDraw::Line(P(p0 * shape.radius), P(p1 * shape.radius), col);
                DebugDraw::Line(P(vec3(-p0.x, p0.y, -p0.z) * shape.radius), P(vec3(-p1.x, p1.y, -p1.z) * shape.radius), col);
            }
        }
        break;
    case Box: {
        vec3 h = shape.boxSize * 0.5f;
        for (int a = 0; a < 3; ++a)
            for (int s1 = -1; s1 <= 1; s1 += 2)
                for (int s2 = -1; s2 <= 1; s2 += 2) {
                    vec3 p0(0.0f), p1(0.0f);
                    int b = (a + 1) % 3, c = (a + 2) % 3;
                    p0[a] = -h[a]; p1[a] = h[a]; p0[b] = p1[b] = s1 * h[b]; p0[c] = p1[c] = s2 * h[c];
                    DebugDraw::Line(P(p0), P(p1), col);
                }
        break;
    }
    case Circle: circle(shape.radius, 0.0f, shape.arc); break;
    case Edge: DebugDraw::Line(P(vec3(-shape.radius, 0, 0)), P(vec3(shape.radius, 0, 0)), col); break;
    case Point: DebugDraw::Sphere(P(vec3(0.0f)), 0.1f, col, 12); break;
    }
    DebugDraw::Line(P(vec3(0.0f)), P(vec3(0.0f, 0.6f, 0.0f)), vec4(0.3f, 1.0f, 0.3f, 1.0f));   // which way they go
}

REGISTER_COMPONENT(ParticleSystem, "Effects/Particle System")

} // namespace BE
