// =============================================================================
//  Brick.h  -  The engine's version of a Unity GameObject.
//
//  * A Brick with NO components is an "empty brick" (Unity: empty GameObject).
//  * Every Brick has a Transform (position / rotation / scale) built in.
//  * A Brick can have child Bricks: "a brick under a brick".  Children move,
//    rotate and scale together with their parent.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include "Scene/Component.h"
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

namespace BE {

class Scene;

struct Transform {
    vec3 position { 0.0f };
    vec3 rotation { 0.0f };   // Euler angles in degrees (X, Y, Z) - like Unity's inspector
    vec3 scale    { 1.0f };

    mat4 LocalMatrix() const { return TRS(position, rotation, scale); }
    quat LocalRotation() const { return EulerToQuat(rotation); }
};

class Brick {
public:
    uint64_t    id = 0;            // unique id, saved in scene files
    std::string name = "Brick";
    bool        active = true;
    bool        hideInExplorer = false;   // not listed in the Foundation Explorer (e.g. the Scene Settings brick)
    Transform   transform;

    // ---- Hierarchy ----
    Brick*                     GetParent()   const { return m_parent; }
    const std::vector<Brick*>& GetChildren() const { return m_children; }
    void   SetParent(Brick* newParent, bool keepWorldPosition = true);
    bool   IsAncestorOf(const Brick* other) const;
    int    GetSiblingIndex() const;
    void   SetSiblingIndex(int index);
    Brick* FindChild(const std::string& childName, bool recursive = true) const;

    // ---- Components ----
    bool IsEmpty() const { return m_components.empty(); }   // "empty brick"
    // True if the brick has a component that isn't hidden -> its icon "lights up".
    // (Transform is built in and never counts.)
    bool HasVisibleComponents() const {
        for (auto& c : m_components) if (!c->IsHidden()) return true;
        return false;
    }
    const std::vector<std::unique_ptr<Component>>& GetComponents() const { return m_components; }

    template<class T> T* AddComponent() {
        T* raw = new T();
        AttachComponent(std::unique_ptr<Component>(raw));
        return raw;
    }
    Component* AddComponent(const std::string& typeName);           // by registered name
    Component* AttachComponent(std::unique_ptr<Component> component);
    void       RemoveComponent(Component* component);
    void       MoveComponent(Component* component, int direction);   // -1 up, +1 down

    template<class T> T* GetComponent() const {
        for (auto& c : m_components) if (T* t = dynamic_cast<T*>(c.get())) return t;
        return nullptr;
    }
    template<class T> std::vector<T*> GetComponents() const {
        std::vector<T*> out;
        for (auto& c : m_components) if (T* t = dynamic_cast<T*>(c.get())) out.push_back(t);
        return out;
    }
    template<class T> T* GetComponentInChildren() const {
        if (T* t = GetComponent<T>()) return t;
        for (Brick* c : m_children) if (T* t = c->GetComponentInChildren<T>()) return t;
        return nullptr;
    }

    // ---- World space ----
    // Kept between calls: worked out again only when this brick's transform (or a parent's) changed.
    mat4 WorldMatrix() const;
    vec3 WorldPosition() const { return vec3(WorldMatrix()[3]); }
    void SetWorldMatrix(const mat4& world);     // used by the gizmo
    void SetWorldPosition(const vec3& world);   // used by physics
    // Direction vectors in world space. The engine is right-handed like OpenGL:
    // Forward = local -Z (cameras look down -Z), Right = +X, Up = +Y.
    vec3 Forward() const;
    vec3 Right() const;
    vec3 Up() const;

    // ---- State ----
    bool   IsActiveInHierarchy() const;
    bool   IsPendingDestroy() const { return m_pendingDestroy; }
    Scene* GetScene() const { return m_scene; }

    // Destroy this brick (and its children).  When it actually disappears is
    // decided by Project Settings > Memory (Immediate / End of frame / Incremental).
    void Destroy();

private:
    friend class Scene;
    Scene*                                  m_scene = nullptr;
    Brick*                                  m_parent = nullptr;
    std::vector<Brick*>                     m_children;
    std::vector<std::unique_ptr<Component>> m_components;
    bool                                    m_pendingDestroy = false;

    // World matrix cache (kept last: older code still lines up). The transform fields are written directly
    // by everyone, so instead of "dirty" flags the cache remembers the values it was made from.
    const mat4& CachedWorld() const;
    mutable mat4         m_world { 1.0f };
    mutable mat4         m_local { 1.0f };
    mutable vec3         m_cachedPosition { 0.0f }, m_cachedRotation { 0.0f }, m_cachedScale { 1.0f };
    mutable const Brick* m_cachedParent = nullptr;
    mutable uint64_t     m_cachedParentStamp = 0;   // the parent's m_worldStamp when m_world was made
    mutable uint64_t     m_worldStamp = 0;          // changes whenever m_world does
    mutable bool         m_cacheValid = false;
};

template<class T> T* Component::GetComponent() const { return m_brick ? m_brick->GetComponent<T>() : nullptr; }

} // namespace BE
