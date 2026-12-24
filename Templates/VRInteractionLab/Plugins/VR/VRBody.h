// VRBody.h - a body for the VR player (see VR.h).
//
// Goes on a Box Person (Brick > Create > Character > Box Person) under the VR Rig. Every frame the VR Rig poses
// it from your head and hands: the hips hang under your head, the spine leans to reach your neck, the arms bend at
// the elbows to reach your hands, and the legs bend at the knees with the feet planted on the floor - a foot
// steps when you move too far from it. It finds its joints by name (Hips, Spine, Neck, Head, Left/Right Shoulder,
// Elbow, Hand, Hip, Knee, Foot), so a rigged model with those joint names works too.
#pragma once
#include "VR/VR.h"

namespace BE {

class VRBody : public Component {
    BRICK_COMPONENT(VRBody)
public:
    bool  hideHead = true;          // your own head box would sit right in front of your eyes
    bool  hideHands = true;         // the blue hands are your hands; the box hands hide
    float stepDistance = 0.3f;      // a foot steps once it's this far from where it belongs
    float stepTime = 0.2f;          // seconds a step takes
    bool  includeLegs = true;       // off: no legs (hidden, their hitboxes too) - a body like Gorilla Tag's

    void Reflect(Reflector& r) override;
    void Start() override;
    // (the VR Rig) head: the head camera's world matrix; hands: the wrists' world matrices (their -Z points along the
    // hand to the fingers, +Z back along the forearm), nullptr = hanging at the side
    void Pose(const mat4& head, const mat4* leftHand, const mat4* rightHand, float dt);
    // (the VR Rig, desktop mode) sizes the body so its eyes are this high: standing, not crouching under the camera
    void FitEyeHeight(float eyeHeight);

private:
    enum J { Hips, Spine, Neck, Head, LShoulder, LElbow, LHand, RShoulder, RElbow, RHand, LHip, LKnee, LFoot, RHip, RKnee, RFoot, Count };
    Brick* m_j[Count] {};
    float  m_upper = 0.28f, m_fore = 0.27f, m_thigh = 0.42f, m_shin = 0.43f, m_hipsHeight = 0.95f;
    float  m_yaw = 0.0f;
    bool   m_started = false;
    struct Foot { vec3 planted { 0.0f }, from { 0.0f }, to { 0.0f }; float t = 1.0f; vec3 normal { 0.0f, 1.0f, 0.0f }; } m_feet[2];
    float  Ground(const vec3& at, vec3* normal = nullptr) const;   // (normal: which way the floor faces there - slopes)
    vec3   m_elbowScale[2] { vec3(1.0f), vec3(1.0f) };              // the elbows' own scale (a forearm stretches from it)
    float  m_eyeHeight = 1.72f;                                     // where its own eyes are (from its Head joint)
    bool   m_fitted = false;
    void   Measure();
};

} // namespace BE
