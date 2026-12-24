// VRRig.h - the VR player (see VR.h).
#pragma once
#include "VR/VR.h"
#include "XR/XR.h"
#include "Graphics/Framebuffer.h"
#include <memory>

namespace BE {

class VRHand;

class VRRig : public Component, public IFrameRenderer {
    BRICK_COMPONENT(VRRig)
public:
    // ---- moving ----
    float moveSpeed = 2.0f;          // m/s, left stick (desktop: WASD); 0 = no walking from the controller (arm-swing games)
    int   turnMode = 0;              // 0 snap, 1 smooth (right stick)
    float snapAngle = 30.0f;
    float turnSpeed = 90.0f;         // smooth turning, degrees/s
    bool  teleport = true;           // push the right stick forward, aim, let go
    float teleportRange = 15.0f;
    bool  jumping = false;           // A / X button (desktop: Space) - needs a Character Controller with gravity
    float jumpHeight = 1.0f;         // metres
    // ---- desktop mode (no headset) ----
    int   desktopLook = 0;           // 0 first person (the mouse turns you, the cursor hides), 1 mouse pointer (right button looks)
    float eyeHeight = 1.6f;
    float mouseLook = 0.15f;         // degrees per pixel, right mouse button held
    float reach = 6.0f;              // how far the mouse hand reaches
    bool  smoothSteps = true;        // the view glides up and down stairs instead of jumping a step at a time
    // ---- headset ----
    float renderScale = 1.0f;        // eye picture size vs the headset's recommended size

    ~VRRig() override;
    void Reflect(Reflector& r) override;
    void Start() override;
    void Update(float dt) override;
    void OnDestroy() override;
    void RenderFrame(const Scene& scene, double time, bool playing) override;

    Brick* Head() const;
    VRHand* Hand(int side) const;

private:
    struct Session;                                 // everything OpenXR (VRRig.cpp)
    std::unique_ptr<Session> m_xr;
    bool  m_started = false;
    float m_pitch = 0.0f;                           // desktop look
    bool  m_turned = false;                         // snap turn: wait for the stick to come back
    bool  m_aiming = false;                         // teleport
    bool  m_teleportValid = false;
    vec3  m_teleportPoint { 0.0f };
    uint64_t m_markerId = 0;                        // where a teleport would land (by id: never a dangling pointer)
    vec3  m_lastGrab[3] {};                         // for hand velocities

    void DesktopUpdate(float dt);
    void HeadsetLocomotion(float dt);
    void TurnAroundHead(float degrees);
    void UpdateMarker(bool show, const vec3& at);
    void TryJump(bool pressed);
    float m_eyeLag = 0.0f;                          // smooth steps: how far the view still trails the body
    float m_lastY = 0.0f;
    bool  m_haveLastY = false, m_jumpHeld = false;
    uint64_t m_crosshairId = 0;                     // first person: the dot in the middle of the view
    Brick* Spawned(uint64_t id) const { return id && GetScene() ? GetScene()->Find(id) : nullptr; }
    bool  m_vsyncOff = false, m_vsyncBefore = true; // a headset session turned VSync off (put back when it ends)
    bool  m_sticky = false, m_swallowClick = false; // first person: a thing stays in the hand until the next click
    void  RestoreVSync();
};

// A blue hand. Its visuals are made when Play starts (children named Hand Model / Controller Model / Joints).
class VRHand : public Component {
    BRICK_COMPONENT(VRHand)
public:
    int  side = 0;                                  // 0 left, 1 right
    vec4 color { 0.25f, 0.55f, 1.0f, 1.0f };
    bool showController = true;                     // the controller inside the hand while you hold it

    void Reflect(Reflector& r) override;
    void Start() override;

    // The VR Rig sets these every frame
    enum class Mode { Hidden, Controller, Hand, HandTracking, Mouse };   // Hand: the hand without the controller
    void SetMode(Mode m);
    void SetCurl(float grip, float trigger);        // fingers close as you squeeze
    void SetJoints(const vec3* worldPositions, const float* radii, int count);   // hand tracking (26 joints)
    void SetArm(float length);                      // desktop: a forearm from the wrist back this far (0 = none)
    Mode CurrentMode() const { return m_mode; }

private:
    Mode m_mode = Mode::Hidden;
    Brick* m_model = nullptr;                       // palm + fingers
    Brick* m_controller = nullptr;
    Brick* m_joints = nullptr;
    std::vector<Brick*> m_fingers, m_jointBricks;
    float m_curl = -1.0f;
    void Build();
    Brick* m_arm = nullptr;                         // the wrist + forearm (desktop)
    Brick* m_forearm = nullptr;                     // (stretched along its length to reach the shoulder)
};

} // namespace BE
