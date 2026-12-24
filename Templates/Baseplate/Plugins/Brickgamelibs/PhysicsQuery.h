// =============================================================================
//  PhysicsQuery.h (Brickgamelibs) - ask the physics world questions.
//
//      RaycastHit hit;
//      if (Physics::Raycast(eye, forward, 50.0f, hit))
//          Log::Info("Looking at %s, %.1f m away", hit.brick->name.c_str(), hit.distance);
//
//      for (Brick* b : Physics::OverlapSphere(explosionPos, 4.0f)) ...
//
//      // a shot: the world and body parts (hitboxes), not the players' movement capsules
//      if (Physics::Raycast(gun, aim, 100.0f, hit, false, Physics::Shots)) ...
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <vector>

namespace BE {

class Brick;
class Collider;

struct RaycastHit {
    Brick*    brick = nullptr;
    Collider* collider = nullptr;
    vec3      point { 0.0f };
    float     distance = 0.0f;
    vec3      normal { 0.0f, 1.0f, 0.0f };   // which way the surface faces where it was hit (up = a floor)
};

struct Physics {
    // Layer masks: which collider layers (Collider "Layer") a query sees.
    //   Default   the world          Character  movement capsules (Character Controller)
    //   Hitbox    body parts for shots: only queries that ask for them see them
    enum Layers { Default = 1, Character = 2, Hitbox = 4,
                  World = Default | Character,          // what you can stand on / bump into (the default)
                  Shots = Default | Hitbox,             // what a bullet hits: the world + body parts, not movement capsules
                  Everything = Default | Character | Hitbox };

    // Closest collider hit by the ray (triggers are ignored unless hitTriggers)
    static bool Raycast(const vec3& origin, const vec3& direction, float maxDistance, RaycastHit& hit,
                        bool hitTriggers = false, int layers = World);
    // Every brick whose collider touches the sphere
    static std::vector<Brick*> OverlapSphere(const vec3& center, float radius, bool includeTriggers = true, int layers = World);
};

} // namespace BE
