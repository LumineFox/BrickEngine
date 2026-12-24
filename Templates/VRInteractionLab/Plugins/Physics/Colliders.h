// =============================================================================
//  Colliders.h  (Plugin)  -  Shapes used for collisions.
//
//  BoxCollider, SphereCollider, CapsuleCollider, MeshCollider (and the Character
//  Controller, a capsule that walks: CharacterController.h).  A brick with a
//  collider but no DynamicBone is static (floors, walls).
//
//  Layers: Default (the world), Character (players' movement capsules) and
//  Hitbox (body parts that shots hit: physics ignores them, only raycasts that
//  ask for them see them).  Notes on this first version:
//    * Boxes are treated as axis-aligned in world space (rotation enlarges them).
//    * MeshCollider uses the mesh's bounding box.
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"

namespace BE {

struct WorldShape {
    enum Kind { Sphere, Box, Capsule } kind = Box;
    vec3  center { 0.0f };      // sphere center
    float radius = 0.5f;        // sphere / capsule radius
    vec3  a { 0.0f }, b { 0.0f };       // capsule: the line between its two end spheres
    vec3  min { 0.0f }, max { 0.0f };   // box (world-space AABB); for spheres + capsules, their bounds
    // a box that is turned (not lined up with the world axes - ramps, slopes, tilted planes): the real box is
    // boxCenter + axes * (-half .. half); min/max are its bounds. Lined-up boxes leave this off.
    bool  oriented = false;
    vec3  boxCenter { 0.0f }, half { 0.0f };
    mat3  axes { 1.0f };                // unit axes (columns)
};

// Collider layers (a bit each, for layer masks)
enum ColliderLayer { LayerDefault = 0, LayerCharacter = 1, LayerHitbox = 2 };
inline int LayerBit(int layer) { return 1 << layer; }

class Collider : public Component, public IGizmoSource {
public:
    vec3  center { 0.0f };       // offset from the brick, local space
    bool  isTrigger = false;     // no pushing; fires OnTriggerEnter instead
    float bounciness = 0.0f;     // 0 = no bounce, 1 = perfect bounce
    float friction = 0.4f;
    int   layer = LayerDefault;  // Default, Character (movement capsules), Hitbox (body parts for shots)

    virtual WorldShape GetWorldShape() const = 0;
    virtual void DrawGizmo(const vec4& color) const;   // editor outline
    void DrawGizmos(bool selected) override {           // green, like Unity
        DrawGizmo(selected ? vec4(0.4f, 1.0f, 0.4f, 1.0f) : vec4(0.4f, 1.0f, 0.4f, 0.45f));
    }

protected:
    void ReflectCommon(Reflector& r) {
        r.Field("Is Trigger", isTrigger);
        r.Field("Center", center);
        r.Field("Bounciness", bounciness, Range(0.0f, 1.0f));
        r.Field("Friction", friction, Range(0.0f, 1.0f));
        r.Enum("Layer", layer, { "Default", "Character", "Hitbox" });
        if (!r.IsLoading() && !r.IsSaving() && layer == LayerHitbox)
            r.Info("Hitbox: physics and walking ignore it; shots (raycasts asking for hitboxes) hit it.");
    }
};

class BoxCollider : public Collider {
    BRICK_COMPONENT(BoxCollider)
public:
    vec3 size { 1.0f };
    WorldShape GetWorldShape() const override;
    void Reflect(Reflector& r) override { ReflectCommon(r); r.Field("Size", size); }
};

class SphereCollider : public Collider {
    BRICK_COMPONENT(SphereCollider)
public:
    float radius = 0.5f;
    WorldShape GetWorldShape() const override;
    void DrawGizmo(const vec4& color) const override;
    void Reflect(Reflector& r) override { ReflectCommon(r); r.Field("Radius", radius); }
};

// A pill: a cylinder with round ends (players, characters, limbs). Height includes the round ends.
class CapsuleCollider : public Collider {
    BRICK_COMPONENT(CapsuleCollider)
public:
    float radius = 0.5f;
    float height = 2.0f;
    int   direction = 1;         // the long axis: 0 X, 1 Y, 2 Z (local)
    WorldShape GetWorldShape() const override;
    void DrawGizmo(const vec4& color) const override;
    void Reflect(Reflector& r) override {
        ReflectCommon(r);
        r.Field("Radius", radius);
        r.Field("Height", height);
        r.Enum("Direction", direction, { "X", "Y", "Z" });
    }
};

class MeshCollider : public Collider {
    BRICK_COMPONENT(MeshCollider)
public:
    WorldShape GetWorldShape() const override;
    void Reflect(Reflector& r) override {
        ReflectCommon(r);
        r.Info("Uses the bounding box of this brick's Mesh Renderer.");
    }
};

} // namespace BE
