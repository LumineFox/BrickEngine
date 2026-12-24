// VRInteractables.h - things to touch in VR (see VR.h): Interactive Button, Slider, Grabbable, Snapper, Snap Receiver.
// Each works with hands (poke / grip / pinch) and, in desktop mode, with the mouse.
#pragma once
#include "VR/VR.h"
#include <functional>

namespace BE {

// Press it with a fingertip (or click it). The brick itself is the cap: it moves down along its own -Y.
class InteractiveButton : public Component {
    BRICK_COMPONENT(InteractiveButton)
public:
    int   mode = 0;                     // 0 Momentary (on while held), 1 Toggle (each press flips it)
    float pressDepth = 0.012f;          // how far the cap goes down (metres)
    float buzz = 0.5f;                  // controller buzz when it clicks (0 = none)
    bool  on = false;                   // read it from scripts: Comps.GetField(b, "InteractiveButton", "On")
    std::function<void(bool)> onChanged;   // C++: called with the new On

    void Reflect(Reflector& r) override;
    void Start() override;
    void Update(float dt) override;
private:
    vec3  m_rest { 0.0f };
    bool  m_pressed = false, m_mouse = false;
    float m_depth = 0.0f;
};

// A knob on a track: grab it and slide it. The brick is the knob; the track runs along its own X axis.
class Slider : public Component {
    BRICK_COMPONENT(Slider)
public:
    float length = 0.3f;                // track length (in the parent's units)
    float minValue = 0.0f, maxValue = 1.0f;
    float value = 0.0f;                 // Comps.GetField(b, "Slider", "Value")
    int   notches = 0;                  // 0 = slides freely; 5 = five stops (buzz at each)
    float grabRadius = 0.06f;
    std::function<void(float)> onChanged;

    void Reflect(Reflector& r) override;
    void Start() override;
    void Update(float dt) override;
    float Fraction() const;             // 0..1 along the track
private:
    vec3 m_center { 0.0f };
    int  m_holder = -1, m_notch = -1;
    void Place(float t);
};

// Pick it up and throw it. A Dynamic Bone (physics) on the same brick is held still while you hold it.
class Grabbable : public Component {
    BRICK_COMPONENT(Grabbable)
public:
    float grabRadius = 0.05f;           // reach around its size
    float throwStrength = 1.0f;         // 0 = drop, 1 = your hand's speed
    int   heldBy = -1;                  // -1 not held, 0 left, 1 right, 2 mouse

    void Reflect(Reflector& r) override;
    void Update(float dt) override;
    void Drop();
private:
    mat4 m_offset { 1.0f };
    bool m_wasKinematic = false;
    // while held its colliders are on the Hitbox layer: it doesn't push you (your capsule) or other things around
    std::vector<std::pair<Component*, int>> m_layers;
    void SetHeldLayers(bool held);
};

class SnapReceiver;

// Goes with a Grabbable: let go of it near a Snap Receiver with the same Tag and it clicks into place.
class Snapper : public Component {
    BRICK_COMPONENT(Snapper)
public:
    std::string tag = "Battery";
    void Reflect(Reflector& r) override;
    void Update(float dt) override;
    void OnDestroy() override;

    void WhileHeld();                   // (Grabbable) shows the slot it would go into
    bool TrySnap();                     // (Grabbable) on letting go
    void Unsnap();                      // (Grabbable) on picking it up again
    SnapReceiver* SnappedTo() const { return m_receiver; }
    void Forget() { m_receiver = nullptr; }   // (Snap Receiver) the slot is going away
private:
    SnapReceiver* m_receiver = nullptr;
    SnapReceiver* Nearest() const;
};

// A slot for Snappers with the same Tag. The snapped brick takes this brick's position and rotation.
class SnapReceiver : public Component {
    BRICK_COMPONENT(SnapReceiver)
public:
    std::string tag = "Battery";
    float snapRadius = 0.15f;
    bool  showPreview = true;           // a see-through copy shows where it will go
    bool  occupied = false;             // Comps.GetField(b, "SnapReceiver", "Occupied")

    void Reflect(Reflector& r) override;
    void Update(float dt) override;
    void OnDestroy() override;

    Brick* Occupant() const { return m_occupant; }
    void SetOccupant(Brick* snapper);   // (Snapper)
    void Preview(Brick* snapper);       // (Snapper) show the preview this frame
private:
    Brick* m_occupant = nullptr;
    uint64_t m_previewId = 0;           // (by id: whatever removes bricks can't leave us a dangling pointer)
    float  m_previewTime = -1.0f;
    Brick* PreviewBrick() const;
};

} // namespace BE
