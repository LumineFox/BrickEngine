// =============================================================================
//  Transforms.h (Brickgamelibs) - position, rotation, scale and parenting of a
//  brick.  Every brick has a Transform; these functions read and change it.
//
//      Transforms::SetPosition(b, {0, 2, 0});            // world space
//      Transforms::Rotate(b, {0, 90 * dt, 0});           // degrees
//      Transforms::SetParent(b, other);                  // a brick under a brick
//      vec3 tip = Transforms::TransformPoint(b, {0, 1, 0});
//
//  "Local" = relative to the parent brick.  Without "Local" = world space.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <vector>
#include <string>

namespace BE {

class Brick;

struct Transforms {
    // ---- Position ----
    static vec3 GetPosition(const Brick* b);                       // world
    static void SetPosition(Brick* b, const vec3& world);
    static vec3 GetLocalPosition(const Brick* b);
    static void SetLocalPosition(Brick* b, const vec3& local);
    static void Translate(Brick* b, const vec3& delta, bool worldSpace = true);

    // ---- Rotation (Euler degrees, like the Inspector) ----
    static vec3 GetRotation(const Brick* b);                       // world
    static void SetRotation(Brick* b, const vec3& worldDegrees);
    static vec3 GetLocalRotation(const Brick* b);
    static void SetLocalRotation(Brick* b, const vec3& degrees);
    static void Rotate(Brick* b, const vec3& degrees, bool worldSpace = false);
    static void LookAt(Brick* b, const vec3& worldTarget);         // Forward (-Z) points at the target
    static void LookAt(Brick* b, const Brick* target);

    // ---- Scale ----
    static vec3 GetLocalScale(const Brick* b);
    static void SetLocalScale(Brick* b, const vec3& scale);
    static void SetUniformScale(Brick* b, float scale);
    static vec3 GetWorldScale(const Brick* b);

    // ---- Directions (world space, normalized) ----
    static vec3 Forward(const Brick* b);    // -Z
    static vec3 Right(const Brick* b);      // +X
    static vec3 Up(const Brick* b);         // +Y

    // ---- Space conversion ----
    static vec3 TransformPoint(const Brick* b, const vec3& local);        // local -> world
    static vec3 InverseTransformPoint(const Brick* b, const vec3& world); // world -> local
    static vec3 TransformDirection(const Brick* b, const vec3& localDir);
    static mat4 WorldMatrix(const Brick* b);

    // ---- Parenting ("a brick under a brick") ----
    static void   SetParent(Brick* b, Brick* parent, bool keepWorldPosition = true);
    static Brick* GetParent(const Brick* b);
    static Brick* GetRoot(Brick* b);
    static int    ChildCount(const Brick* b);
    static Brick* GetChild(const Brick* b, int index);
    static Brick* FindChild(const Brick* b, const std::string& name, bool recursive = true);
    static std::vector<Brick*> GetChildren(const Brick* b);
    static void   DetachChildren(Brick* b);                         // children move to the scene root
    static int    GetSiblingIndex(const Brick* b);
    static void   SetSiblingIndex(Brick* b, int index);

    // ---- Misc ----
    static float Distance(const Brick* a, const Brick* b);
    static void  Reset(Brick* b);                                   // position 0, rotation 0, scale 1
};

} // namespace BE
