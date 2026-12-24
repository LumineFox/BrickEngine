// =============================================================================
//  Component.h  -  Base class for everything you can attach to a Brick.
//
//  Writing a component (put it in Assets/Scripts/ or Plugins/):
//
//      #include "Engine.h"
//      using namespace BE;
//
//      class Spinner : public Component {
//          BRICK_COMPONENT(Spinner)
//      public:
//          float speed = 90.0f;
//          void Reflect(Reflector& r) override { r.Field("Speed", speed); }
//          void Update(float dt) override { transform().rotation.y += speed * dt; }
//      };
//      REGISTER_COMPONENT(Spinner, "Scripts/Spinner")
//
//  The lifecycle mirrors Unity:  Awake -> Start -> (FixedUpdate / Update /
//  LateUpdate every frame) -> OnDestroy.  They only run in Play mode.
// =============================================================================
#pragma once
#include "Core/Reflect.h"
#include <string>
#include <vector>

namespace BE {

class Brick;
class Scene;
struct Transform;

class Component {
public:
    virtual ~Component();   // defined in the engine: one type info for engine and game code (Android)

    // Filled in by BRICK_COMPONENT(Type)
    virtual const char* TypeName() const = 0;

    // Expose fields to the Inspector + scene files (see Reflect.h)
    virtual void Reflect(Reflector& /*r*/) {}

    // ---- Lifecycle (Play mode only) ----
    virtual void Awake() {}
    virtual void Start() {}
    virtual void FixedUpdate(float /*fixedDt*/) {}
    virtual void Update(float /*dt*/) {}
    virtual void LateUpdate(float /*dt*/) {}
    virtual void OnDestroy() {}
    virtual void OnCollisionEnter(Brick* /*other*/) {}
    virtual void OnCollisionExit(Brick* /*other*/) {}
    virtual void OnTriggerEnter(Brick* /*other*/) {}    // a collider with "Is Trigger" was touched
    virtual void OnTriggerExit(Brick* /*other*/) {}

    // Editor + Play: called after a field was changed in the Inspector or loaded
    virtual void OnValidate() {}

    // Components that should be added together with this one (Unity's
    // [RequireComponent]). The editor adds any that are missing.
    virtual std::vector<std::string> RequiredComponents() const { return {}; }

    // ---- Helpers ----
    Brick*     GetBrick() const { return m_brick; }
    Scene*     GetScene() const;
    Transform& transform() const;
    template<class T> T* GetComponent() const;   // defined in Brick.h

    bool enabled = true;

    // Hidden components don't "light up" the brick icon in the Foundation
    // Explorer, and aren't listed in the Inspector unless "Show hidden" is on.
    // Use it for helper/essential components the user shouldn't fiddle with
    // (the built-in Transform behaves this way: every brick has one).
    void SetHidden(bool hide) { m_hidden = hide; }
    bool IsHidden() const     { return m_hidden; }

private:
    bool   m_hidden  = false;
    friend class Brick;
    friend class Scene;
    Brick* m_brick   = nullptr;
    bool   m_awoken  = false;
    bool   m_started = false;
};

} // namespace BE

// Put inside the class body.  Gives the component its type name.
#define BRICK_COMPONENT(Type)                                              \
    public:                                                                \
        static const char* StaticTypeName() { return #Type; }              \
        const char* TypeName() const override { return #Type; }            \
    private:

// Put once in the .cpp (or at the bottom of a script).  Adds it to the
// "Add Component" menu under MenuPath, e.g. "Physics/Box Collider".
#define REGISTER_COMPONENT(Type, MenuPath)                                 \
    static ::BE::ComponentRegistrar<Type> s_beRegistrar_##Type(#Type, MenuPath);

#include "Scene/ComponentRegistry.h"
