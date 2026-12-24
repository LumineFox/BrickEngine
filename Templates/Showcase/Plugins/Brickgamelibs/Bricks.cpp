#include "Brickgamelibs/Bricks.h"
#include "Brickgamelibs/Timers.h"
#include "Rendering/MeshRenderer.h"
#include "Rendering/Material.h"
#include "Physics/Colliders.h"
#include "Scene/SceneSerializer.h"
#include "Core/Log.h"
#include <cmath>

namespace BE {

static Scene* RequireScene(const char* what)
{
    Scene* s = Scene::Active();
    if (!s) Log::Warn("Bricks::%s only works while the game is playing", what);
    return s;
}

Brick* Bricks::Find(const std::string& name)
{
    if (Scene* s = Scene::Active())
        for (Brick* b : s->AllBricksCached()) if (b->name == name && !b->IsPendingDestroy()) return b;   // (the kept list: nothing changes while it looks)
    return nullptr;
}

std::vector<Brick*> Bricks::FindAllNamed(const std::string& name)
{
    std::vector<Brick*> out;
    if (Scene* s = Scene::Active())
        for (Brick* b : s->AllBricksCached()) if (b->name == name && !b->IsPendingDestroy()) out.push_back(b);
    return out;
}

Brick* Bricks::Spawn(const std::string& name, const vec3& position, Brick* parent)
{
    Scene* s = RequireScene("Spawn");
    if (!s) return nullptr;
    Brick* b = s->CreateBrick(name, parent);
    b->transform.position = position;
    return b;
}

Brick* Bricks::SpawnShape(Shape shape, const vec3& position, const vec4& color, bool withCollider)
{
    static const char* names[] = { "Cube", "Sphere", "Plane", "Cylinder" };
    Brick* b = Spawn(names[shape], position);
    if (!b) return nullptr;
    MeshRenderer* mr = b->AddComponent<MeshRenderer>();
    mr->shape = shape;
    b->AddComponent<Material>()->SetColor("u_Color", color);
    if (withCollider) {
        if (shape == Sphere) b->AddComponent<SphereCollider>();
        else if (shape == Plane) b->AddComponent<MeshCollider>();
        else if (shape == Cylinder) b->AddComponent<BoxCollider>()->size = vec3(1, 2, 1);
        else b->AddComponent<BoxCollider>();
    }
    return b;
}

Brick* Bricks::Clone(const Brick* original)
{
    Scene* s = RequireScene("Clone");
    if (!s || !original) return nullptr;
    Json tree = SceneSerializer::SerializeBrickTree(original);
    return SceneSerializer::InstantiateBrickTree(*s, tree, original->GetParent(), /*newIds*/ true);
}

Brick* Bricks::Clone(const Brick* original, const vec3& position)
{
    Brick* b = Clone(original);
    if (b) b->SetWorldPosition(position);
    return b;
}

void Bricks::Destroy(Brick* brick, float delaySeconds)
{
    if (!brick) return;
    if (delaySeconds <= 0.0f) { brick->Destroy(); return; }
    uint64_t id = brick->id;
    Timers::After(delaySeconds, [id]() {
        if (Scene* s = Scene::Active()) if (Brick* b = s->Find(id)) b->Destroy();
    });
}

void Bricks::Translate(Brick* b, const vec3& delta, bool worldSpace)
{
    if (!b) return;
    if (worldSpace) b->SetWorldPosition(b->WorldPosition() + delta);
    else b->transform.position += b->transform.LocalRotation() * delta;
}

void Bricks::LookAt(Brick* b, const vec3& target)
{
    if (!b) return;
    vec3 dir = target - b->WorldPosition();
    if (glm::length(dir) < 1e-6f) return;
    dir = glm::normalize(dir);
    float yaw = std::atan2(-dir.x, -dir.z);                       // forward is -Z
    float pitch = std::asin(glm::clamp(dir.y, -1.0f, 1.0f));
    b->transform.rotation = vec3(glm::degrees(pitch), glm::degrees(yaw), 0.0f);
}

float Bricks::Distance(const Brick* a, const Brick* b)
{
    return (a && b) ? glm::length(a->WorldPosition() - b->WorldPosition()) : 0.0f;
}

vec3 Bricks::DirectionTo(const Brick* from, const Brick* to)
{
    if (!from || !to) return vec3(0.0f);
    vec3 d = to->WorldPosition() - from->WorldPosition();
    return glm::length(d) > 1e-6f ? glm::normalize(d) : vec3(0.0f);
}

} // namespace BE
