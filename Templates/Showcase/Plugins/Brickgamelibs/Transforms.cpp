#include "Brickgamelibs/Transforms.h"
#include "Scene/Brick.h"
#include <cmath>

namespace BE {

vec3 Transforms::GetPosition(const Brick* b)               { return b ? b->WorldPosition() : vec3(0.0f); }
void Transforms::SetPosition(Brick* b, const vec3& p)      { if (b) b->SetWorldPosition(p); }
vec3 Transforms::GetLocalPosition(const Brick* b)          { return b ? b->transform.position : vec3(0.0f); }
void Transforms::SetLocalPosition(Brick* b, const vec3& p) { if (b) b->transform.position = p; }

void Transforms::Translate(Brick* b, const vec3& delta, bool worldSpace)
{
    if (!b) return;
    if (worldSpace) b->SetWorldPosition(b->WorldPosition() + delta);
    else b->transform.position += b->transform.LocalRotation() * delta;
}

vec3 Transforms::GetRotation(const Brick* b)
{
    if (!b) return vec3(0.0f);
    mat4 m = b->WorldMatrix();
    mat3 r(glm::normalize(vec3(m[0])), glm::normalize(vec3(m[1])), glm::normalize(vec3(m[2])));
    return QuatToEuler(glm::quat_cast(r));
}

void Transforms::SetRotation(Brick* b, const vec3& worldDegrees)
{
    if (!b) return;
    quat world = EulerToQuat(worldDegrees);
    if (Brick* p = b->GetParent()) {
        mat4 pm = p->WorldMatrix();
        mat3 pr(glm::normalize(vec3(pm[0])), glm::normalize(vec3(pm[1])), glm::normalize(vec3(pm[2])));
        world = glm::inverse(glm::quat_cast(pr)) * world;
    }
    b->transform.rotation = QuatToEuler(world);
}

vec3 Transforms::GetLocalRotation(const Brick* b)           { return b ? b->transform.rotation : vec3(0.0f); }
void Transforms::SetLocalRotation(Brick* b, const vec3& d)  { if (b) b->transform.rotation = d; }

void Transforms::Rotate(Brick* b, const vec3& degrees, bool worldSpace)
{
    if (!b) return;
    quat delta = EulerToQuat(degrees);
    quat local = b->transform.LocalRotation();
    b->transform.rotation = QuatToEuler(worldSpace ? delta * local : local * delta);
}

void Transforms::LookAt(Brick* b, const vec3& target)
{
    if (!b) return;
    vec3 dir = target - b->WorldPosition();
    if (glm::length(dir) < 1e-6f) return;
    dir = glm::normalize(dir);
    float yaw = std::atan2(-dir.x, -dir.z);
    float pitch = std::asin(glm::clamp(dir.y, -1.0f, 1.0f));
    SetRotation(b, vec3(glm::degrees(pitch), glm::degrees(yaw), 0.0f));
}

void Transforms::LookAt(Brick* b, const Brick* target) { if (target) LookAt(b, target->WorldPosition()); }

vec3 Transforms::GetLocalScale(const Brick* b)          { return b ? b->transform.scale : vec3(1.0f); }
void Transforms::SetLocalScale(Brick* b, const vec3& s) { if (b) b->transform.scale = s; }
void Transforms::SetUniformScale(Brick* b, float s)     { if (b) b->transform.scale = vec3(s); }

vec3 Transforms::GetWorldScale(const Brick* b)
{
    if (!b) return vec3(1.0f);
    mat4 m = b->WorldMatrix();
    return vec3(glm::length(vec3(m[0])), glm::length(vec3(m[1])), glm::length(vec3(m[2])));
}

vec3 Transforms::Forward(const Brick* b) { return b ? b->Forward() : vec3(0, 0, -1); }
vec3 Transforms::Right(const Brick* b)   { return b ? b->Right()   : vec3(1, 0, 0); }
vec3 Transforms::Up(const Brick* b)      { return b ? b->Up()      : vec3(0, 1, 0); }

vec3 Transforms::TransformPoint(const Brick* b, const vec3& p)        { return b ? vec3(b->WorldMatrix() * vec4(p, 1.0f)) : p; }
vec3 Transforms::InverseTransformPoint(const Brick* b, const vec3& p) { return b ? vec3(glm::inverse(b->WorldMatrix()) * vec4(p, 1.0f)) : p; }
vec3 Transforms::TransformDirection(const Brick* b, const vec3& d)    { return b ? glm::normalize(vec3(b->WorldMatrix() * vec4(d, 0.0f))) : d; }
mat4 Transforms::WorldMatrix(const Brick* b)                          { return b ? b->WorldMatrix() : mat4(1.0f); }

void   Transforms::SetParent(Brick* b, Brick* parent, bool keep) { if (b) b->SetParent(parent, keep); }
Brick* Transforms::GetParent(const Brick* b)                     { return b ? b->GetParent() : nullptr; }
Brick* Transforms::GetRoot(Brick* b)                             { while (b && b->GetParent()) b = b->GetParent(); return b; }
int    Transforms::ChildCount(const Brick* b)                    { return b ? (int)b->GetChildren().size() : 0; }
std::vector<Brick*> Transforms::GetChildren(const Brick* b)      { return b ? b->GetChildren() : std::vector<Brick*>(); }
int    Transforms::GetSiblingIndex(const Brick* b)               { return b ? b->GetSiblingIndex() : -1; }
void   Transforms::SetSiblingIndex(Brick* b, int i)              { if (b) b->SetSiblingIndex(i); }

Brick* Transforms::GetChild(const Brick* b, int index)
{
    if (!b || index < 0 || index >= (int)b->GetChildren().size()) return nullptr;
    return b->GetChildren()[(size_t)index];
}

Brick* Transforms::FindChild(const Brick* b, const std::string& name, bool recursive)
{
    return b ? b->FindChild(name, recursive) : nullptr;
}

void Transforms::DetachChildren(Brick* b)
{
    if (!b) return;
    std::vector<Brick*> kids = b->GetChildren();
    for (Brick* c : kids) c->SetParent(nullptr, true);
}

float Transforms::Distance(const Brick* a, const Brick* b) { return (a && b) ? glm::length(a->WorldPosition() - b->WorldPosition()) : 0.0f; }
void  Transforms::Reset(Brick* b) { if (b) b->transform = Transform(); }

} // namespace BE
