// =============================================================================
//  Bricks.h (Brickgamelibs) - finding, spawning and changing bricks from scripts.
//
//      Brick* player = Bricks::Find("Player");
//      Brick* ball   = Bricks::SpawnShape(Bricks::Sphere, {0, 5, 0}, Random::Color());
//      Bricks::Destroy(ball, 3.0f);                        // gone after 3 seconds
//      auto* body = Bricks::GetOrAdd<DynamicBone>(ball);
//      for (Camera* cam : Bricks::FindAll<Camera>()) ...
//
//  "Find" calls search the scene that is currently playing.
// =============================================================================
#pragma once
#include "Scene/Scene.h"
#include <vector>
#include <string>

namespace BE {

struct Bricks {
    enum Shape { Cube = 0, Sphere = 1, Plane = 2, Cylinder = 3 };

    // ---- Finding ----
    static Brick* Find(const std::string& name);                 // first brick with this name
    static std::vector<Brick*> FindAllNamed(const std::string& name);
    template<class T> static T* FindFirst() {                    // first component of type T in the scene
        if (Scene* s = Scene::Active())
            for (Brick* b : s->AllBricks()) if (b->IsActiveInHierarchy()) if (T* c = b->GetComponent<T>()) return c;
        return nullptr;
    }
    template<class T> static std::vector<T*> FindAll() {         // every component of type T
        std::vector<T*> out;
        if (Scene* s = Scene::Active())
            for (Brick* b : s->AllBricks()) if (b->IsActiveInHierarchy()) for (T* c : b->GetComponents<T>()) out.push_back(c);
        return out;
    }

    // ---- Creating ----
    // An empty brick (no components)
    static Brick* Spawn(const std::string& name, const vec3& position = vec3(0.0f), Brick* parent = nullptr);
    // A visible shape with a Mesh Renderer and matching collider
    static Brick* SpawnShape(Shape shape, const vec3& position, const vec4& color = vec4(1.0f), bool withCollider = true);
    // Copy of a brick and all its children (like Unity's Instantiate)
    static Brick* Clone(const Brick* original, const vec3& position);
    static Brick* Clone(const Brick* original);

    // ---- Removing ----
    static void Destroy(Brick* brick, float delaySeconds = 0.0f);

    // ---- Components ----
    template<class T> static T* GetOrAdd(Brick* b) {
        if (T* c = b->GetComponent<T>()) return c;
        return b->AddComponent<T>();
    }
    template<class T> static bool Has(const Brick* b) { return b && b->GetComponent<T>() != nullptr; }

    // ---- Moving ----
    static void  Translate(Brick* b, const vec3& delta, bool worldSpace = true);
    static void  LookAt(Brick* b, const vec3& worldTarget);      // points Forward (-Z) at the target
    static float Distance(const Brick* a, const Brick* b);
    static vec3  DirectionTo(const Brick* from, const Brick* to); // normalized
};

} // namespace BE
