#include "Scene/Brick.h"
#include "Scene/Scene.h"
#include "Core/Log.h"
#include <glm/gtx/matrix_decompose.hpp>
#include <algorithm>
#include <atomic>

namespace BE {

// ---- Component helpers (need the full Brick type) --------------------------
Scene*     Component::GetScene()  const { return m_brick ? m_brick->GetScene() : nullptr; }
Transform& Component::transform() const { return m_brick->transform; }

// ---- Hierarchy --------------------------------------------------------------
void Brick::SetParent(Brick* newParent, bool keepWorldPosition)
{
    if (newParent == m_parent) return;
    if (newParent == this || (newParent && IsAncestorOf(newParent))) {
        Log::Warn("Can't put '%s' under its own child.", name.c_str());
        return;
    }
    mat4 world = WorldMatrix();

    m_scene->RemoveFromParentList(this);
    m_parent = newParent;
    if (newParent) newParent->m_children.push_back(this);
    else           m_scene->m_roots.push_back(this);

    if (keepWorldPosition) SetWorldMatrix(world);
    m_scene->MarkStructureChanged();
}

bool Brick::IsAncestorOf(const Brick* other) const
{
    for (const Brick* p = other ? other->m_parent : nullptr; p; p = p->m_parent)
        if (p == this) return true;
    return false;
}

int Brick::GetSiblingIndex() const
{
    const auto& list = m_parent ? m_parent->m_children : m_scene->Roots();
    auto it = std::find(list.begin(), list.end(), this);
    return it == list.end() ? -1 : (int)(it - list.begin());
}

void Brick::SetSiblingIndex(int index)
{
    auto& list = m_parent ? m_parent->m_children : m_scene->m_roots;
    auto it = std::find(list.begin(), list.end(), this);
    if (it == list.end()) return;
    list.erase(it);
    index = std::max(0, std::min(index, (int)list.size()));
    list.insert(list.begin() + index, this);
    m_scene->MarkStructureChanged();
}

Brick* Brick::FindChild(const std::string& childName, bool recursive) const
{
    for (Brick* c : m_children) if (c->name == childName) return c;
    if (recursive)
        for (Brick* c : m_children) if (Brick* f = c->FindChild(childName, true)) return f;
    return nullptr;
}

// ---- Components -------------------------------------------------------------
Component* Brick::AddComponent(const std::string& typeName)
{
    std::unique_ptr<Component> c = ComponentRegistry::Create(typeName);
    if (!c) { Log::Error("Unknown component type '%s'", typeName.c_str()); return nullptr; }
    return AttachComponent(std::move(c));
}

Component* Brick::AttachComponent(std::unique_ptr<Component> component)
{
    Component* raw = component.get();
    raw->m_brick = this;
    m_components.push_back(std::move(component));
    if (m_scene) m_scene->MarkStructureChanged();
    raw->OnValidate();
    if (m_scene) m_scene->OnComponentAdded(raw);
    return raw;
}

void Brick::RemoveComponent(Component* component)
{
    auto it = std::find_if(m_components.begin(), m_components.end(),
                           [&](const std::unique_ptr<Component>& c) { return c.get() == component; });
    if (it == m_components.end()) return;
    if (m_scene && m_scene->IsPlaying() && component->m_awoken) component->OnDestroy();
    m_components.erase(it);
    if (m_scene) m_scene->MarkStructureChanged();
}

void Brick::MoveComponent(Component* component, int direction)
{
    for (size_t i = 0; i < m_components.size(); ++i) {
        if (m_components[i].get() != component) continue;
        long j = (long)i + direction;
        if (j < 0 || j >= (long)m_components.size()) return;
        std::swap(m_components[i], m_components[(size_t)j]);
        if (m_scene) m_scene->MarkStructureChanged();
        return;
    }
}

// ---- World space ------------------------------------------------------------
// Every new world matrix gets a new stamp, so a child knows when its parent's changed
static std::atomic<uint64_t> g_worldStamp{ 0 };

const mat4& Brick::CachedWorld() const
{
    bool localChanged = !m_cacheValid || transform.position != m_cachedPosition ||
                        transform.rotation != m_cachedRotation || transform.scale != m_cachedScale;
    if (localChanged) {
        m_local = transform.LocalMatrix();
        m_cachedPosition = transform.position;
        m_cachedRotation = transform.rotation;
        m_cachedScale = transform.scale;
    }
    if (m_parent) {
        const mat4& parentWorld = m_parent->CachedWorld();
        if (localChanged || m_cachedParent != m_parent || m_cachedParentStamp != m_parent->m_worldStamp) {
            m_world = parentWorld * m_local;
            m_cachedParent = m_parent;
            m_cachedParentStamp = m_parent->m_worldStamp;
            m_worldStamp = g_worldStamp.fetch_add(1, std::memory_order_relaxed) + 1;
        }
    } else if (localChanged || m_cachedParent != nullptr) {
        m_world = m_local;
        m_cachedParent = nullptr;
        m_worldStamp = g_worldStamp.fetch_add(1, std::memory_order_relaxed) + 1;
    }
    m_cacheValid = true;
    return m_world;
}

mat4 Brick::WorldMatrix() const { return CachedWorld(); }

void Brick::SetWorldMatrix(const mat4& world)
{
    mat4 local = m_parent ? glm::inverse(m_parent->WorldMatrix()) * world : world;
    vec3 scale, translation, skew;
    vec4 perspective;
    quat rotation;
    if (!glm::decompose(local, scale, rotation, translation, skew, perspective)) return;
    transform.position = translation;
    transform.rotation = QuatToEuler(rotation);
    transform.scale    = scale;
}

void Brick::SetWorldPosition(const vec3& world)
{
    transform.position = m_parent ? vec3(glm::inverse(m_parent->WorldMatrix()) * vec4(world, 1.0f)) : world;
}

vec3 Brick::Forward() const { return glm::normalize(vec3(WorldMatrix() * vec4(0, 0, -1, 0))); }
vec3 Brick::Right()   const { return glm::normalize(vec3(WorldMatrix() * vec4(1, 0, 0, 0))); }
vec3 Brick::Up()      const { return glm::normalize(vec3(WorldMatrix() * vec4(0, 1, 0, 0))); }

// ---- State ------------------------------------------------------------------
bool Brick::IsActiveInHierarchy() const
{
    for (const Brick* b = this; b; b = b->m_parent)
        if (!b->active || b->m_pendingDestroy) return false;
    return true;
}

void Brick::Destroy() { if (m_scene) m_scene->DestroyBrick(this); }

} // namespace BE
