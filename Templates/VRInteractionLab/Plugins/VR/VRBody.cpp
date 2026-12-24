// VRBody.cpp - poses a Box Person from the VR player's head and hands (see VRBody.h).
//
// Arms and legs use "two-bone IK": with the shoulder (or hip), the hand (or foot) and the two bone lengths known,
// the elbow (or knee) is where the two bones meet - on the side a "pole" point says (elbows out and back,
// knees forward).
#include "VR/VRBody.h"
#include <cmath>
#include <algorithm>
#include <functional>

namespace BE {

namespace {
    // A rotation whose local -Y points along `down` (a bone hangs along -Y) and whose -Z faces `forward` as well as it can
    quat Hang(const vec3& down, const vec3& forward)
    {
        vec3 y = -glm::normalize(down);
        vec3 f = forward - y * glm::dot(forward, y);
        if (glm::length(f) < 1e-4f) f = glm::cross(y, vec3(1, 0, 0));
        vec3 z = -glm::normalize(f);
        vec3 x = glm::normalize(glm::cross(y, z));
        z = glm::cross(x, y);
        return glm::quat_cast(mat3(x, y, z));
    }
    quat Upright(const vec3& up, const vec3& forward) { return Hang(-up, forward); }

    void Place(Brick* b, const vec3& pos, const quat& rot)
    {
        if (b) b->SetWorldMatrix(glm::translate(mat4(1.0f), pos) * glm::toMat4(rot));
    }
    void Turn(Brick* b, const quat& rot) { if (b) Place(b, b->WorldPosition(), rot); }

    // where the middle joint goes (elbow / knee)
    vec3 TwoBone(const vec3& root, const vec3& target, float a, float b, const vec3& pole)
    {
        vec3 toT = target - root;
        float d = std::clamp(glm::length(toT), 1e-4f, a + b - 1e-4f);
        vec3 dir = glm::length(toT) > 1e-5f ? glm::normalize(toT) : vec3(0, -1, 0);
        float cosA = std::clamp((a * a + d * d - b * b) / (2.0f * a * d), -1.0f, 1.0f);
        vec3 bend = (pole - root) - dir * glm::dot(pole - root, dir);
        if (glm::length(bend) < 1e-5f) bend = glm::cross(dir, vec3(1, 0, 0));
        bend = glm::normalize(bend);
        float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
        return root + (dir * cosA + bend * sinA) * a;
    }
    // -180..180 (fmod: a huge or broken angle can't keep a loop going)
    float WrapDeg(float a)
    {
        if (!std::isfinite(a)) return 0.0f;
        a = std::fmod(a + 180.0f, 360.0f);
        return (a < 0.0f ? a + 360.0f : a) - 180.0f;
    }
}

void VRBody::Reflect(Reflector& r)
{
    r.Field("Hide Head", hideHead, Tooltip("Your own head box would sit right in front of your eyes"));
    r.Field("Hide Hands", hideHands, Tooltip("The blue VR hands are your hands; the box hands hide"));
    r.Field("Include Legs", includeLegs, Tooltip("Off: no legs - they hide (their hitboxes too), like Gorilla Tag's body"));
    if (includeLegs || r.IsLoading() || r.IsSaving()) {
        r.Field("Step Distance", stepDistance);
        r.Field("Step Time", stepTime);
    }
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("Put it on a Box Person under the VR Rig: it follows your head and hands, elbows and knees bend, "
               "feet step. Joints are found by name (Hips, Spine, Neck, Head, Left/Right Shoulder, Elbow, Hand, Hip, Knee, Foot).");
}

void VRBody::Start()
{
    static const char* names[Count] = { "Hips", "Spine", "Neck", "Head", "Left Shoulder", "Left Elbow", "Left Hand",
                                        "Right Shoulder", "Right Elbow", "Right Hand", "Left Hip", "Left Knee", "Left Foot",
                                        "Right Hip", "Right Knee", "Right Foot" };
    std::function<void(Brick*)> find = [&](Brick* b) {
        for (int j = 0; j < Count; ++j) if (!m_j[j] && b->name == names[j]) m_j[j] = b;
        for (Brick* c : b->GetChildren()) find(c);
    };
    for (Brick* c : GetBrick()->GetChildren()) find(c);
    for (int j = 0; j < Count; ++j)
        if (!m_j[j]) { Log::Warn("VR Body on %s: no joint named %s - it stays still", GetBrick()->name.c_str(), names[j]); return; }
    Measure();
    auto hide = [](Brick* joint) { for (Brick* c : joint->GetChildren()) if (c->GetComponent<MeshRenderer>()) c->active = false; };
    if (hideHead) hide(m_j[Head]);
    if (hideHands) {
        hide(m_j[LHand]); hide(m_j[RHand]);
        // the VR hands are thin: forearms as wide as a wrist, so a hand isn't lost in a block of arm
        for (J e : { LElbow, RElbow })
            for (Brick* c : m_j[e]->GetChildren())
                if (c->GetComponent<MeshRenderer>()) { c->transform.scale.x = std::min(c->transform.scale.x, 0.055f); c->transform.scale.z = std::min(c->transform.scale.z, 0.06f); }
    }
    m_elbowScale[0] = m_j[LElbow]->transform.scale;
    m_elbowScale[1] = m_j[RElbow]->transform.scale;
    if (!includeLegs) for (J j : { LHip, LKnee, LFoot, RHip, RKnee, RFoot }) hide(m_j[j]);
    m_feet[0].planted = m_j[LFoot]->WorldPosition();
    m_feet[1].planted = m_j[RFoot]->WorldPosition();
    m_yaw = WrapDeg(GetBrick()->GetParent() ? GetBrick()->GetParent()->transform.rotation.y : transform().rotation.y);
    m_started = true;
}

// bone lengths and heights from how it's built (and how big it is now)
void VRBody::Measure()
{
    // (at least a centimetre each: a body whose joints sit on top of each other mustn't divide by zero)
    m_upper = std::max(0.01f, glm::distance(m_j[LShoulder]->WorldPosition(), m_j[LElbow]->WorldPosition()));
    m_fore  = std::max(0.01f, glm::distance(m_j[LElbow]->WorldPosition(), m_j[LHand]->WorldPosition()));
    m_thigh = std::max(0.01f, glm::distance(m_j[LHip]->WorldPosition(), m_j[LKnee]->WorldPosition()));
    m_shin  = std::max(0.01f, glm::distance(m_j[LKnee]->WorldPosition(), m_j[LFoot]->WorldPosition()));
    float floor = GetBrick()->WorldPosition().y;
    m_hipsHeight = m_j[Hips]->WorldPosition().y - floor;
    float head = m_j[Head]->WorldPosition().y, hips = m_j[Hips]->WorldPosition().y;
    m_eyeHeight = head - floor + (head - hips) * 0.205f;            // the eyes: a little above the Head joint (Box Person: 1.72 m)
}

void VRBody::FitEyeHeight(float eyeHeight)
{
    if (!m_started || m_fitted || eyeHeight < 0.5f) return;
    m_fitted = true;
    float s = eyeHeight / std::max(m_eyeHeight, 0.1f);
    if (std::fabs(s - 1.0f) < 0.01f) return;
    GetBrick()->transform.scale *= s;
    Measure();
    m_feet[0].planted = m_j[LFoot]->WorldPosition();
    m_feet[1].planted = m_j[RFoot]->WorldPosition();
}

float VRBody::Ground(const vec3& at, vec3* normal) const
{
    RaycastHit hit;
    float floor = GetBrick()->WorldPosition().y;
    if (normal) *normal = vec3(0, 1, 0);
    if (Physics::Raycast(vec3(at.x, floor + 0.6f, at.z), vec3(0, -1, 0), 1.6f, hit, false, Physics::Default)) {
        if (normal && hit.normal.y > 0.5f) *normal = glm::normalize(hit.normal);   // (a floor or slope, not a wall's side)
        return hit.point.y;
    }
    return floor;
}

void VRBody::Pose(const mat4& head, const mat4* leftHand, const mat4* rightHand, float dt)
{
    if (!m_started) return;
    vec3 H = vec3(head[3]);
    quat headRot = glm::quat_cast(mat3(glm::normalize(vec3(head[0])), glm::normalize(vec3(head[1])), glm::normalize(vec3(head[2]))));

    // the body turns with your head, but lags: look over your shoulder without twisting your hips round
    vec3 look = vec3(head * vec4(0, 0, -1, 0));
    look.y = 0.0f;
    if (glm::length(look) > 0.2f) {
        look = glm::normalize(look);
        float headYaw = glm::degrees(std::atan2(-look.x, -look.z));
        float diff = WrapDeg(headYaw - m_yaw);
        if (std::fabs(diff) > 45.0f) m_yaw += diff - (diff > 0 ? 45.0f : -45.0f);
        m_yaw = WrapDeg(m_yaw + WrapDeg(headYaw - m_yaw) * std::min(1.0f, dt * 1.5f));
    }
    quat body = glm::angleAxis(glm::radians(m_yaw), vec3(0, 1, 0));
    vec3 fwd = body * vec3(0, 0, -1), right = body * vec3(1, 0, 0), up(0, 1, 0);

    // hips under the neck; the spine leans to reach it
    vec3 neck = H + headRot * vec3(0.0f, -0.17f, 0.09f);                  // the neck: below and behind your eyes
    float floor = GetBrick()->WorldPosition().y;
    vec3 hips(neck.x, std::min(neck.y - 0.58f, floor + m_hipsHeight), neck.z);
    hips -= fwd * 0.04f;
    Place(m_j[Hips], hips, body);
    vec3 spine = m_j[Spine]->WorldPosition();
    quat spineRot = Upright(neck - spine, fwd);
    Turn(m_j[Spine], spineRot);
    Turn(m_j[Neck], spineRot);
    Turn(m_j[Head], headRot);

    // arms reach for the hands (or hang at the sides)
    for (int side = 0; side < 2; ++side) {
        Brick* sh = m_j[side == 0 ? LShoulder : RShoulder];
        Brick* el = m_j[side == 0 ? LElbow : RElbow];
        Brick* ha = m_j[side == 0 ? LHand : RHand];
        const mat4* hand = side == 0 ? leftHand : rightHand;
        float s = side == 0 ? -1.0f : 1.0f;
        vec3 S = sh->WorldPosition();
        vec3 T = hand ? vec3((*hand)[3]) : S + right * (s * 0.04f) - up * (m_upper + m_fore - 0.03f);
        vec3 pole = S + right * (s * 0.35f) - up * 0.3f - fwd * 0.35f;      // elbows out and back
        if (hand) {                                                         // the forearm carries on from the back of the hand
            vec3 back = glm::normalize(vec3((*hand)[2]));
            pole = glm::mix(pole, T + back * 0.4f - up * 0.3f, 0.65f);  // (and down: elbows hang unless the hand is high)
        }
        // reaching further than the body's arm: the forearm stretches, so it never stops short of the hand
        float stretch = std::clamp((glm::distance(S, T) - m_upper) / std::max(m_fore, 1e-3f), 1.0f, 1.6f);
        if (!hand) stretch = 1.0f;
        vec3 E = TwoBone(S, T, m_upper, m_fore * stretch, pole);
        Turn(sh, Hang(E - S, fwd));
        Turn(el, Hang(T - E, fwd));
        vec3 base = m_elbowScale[side];
        el->transform.scale = vec3(base.x, base.y * stretch, base.z);       // (a bone hangs along -Y: Y is its length)
        if (hand) Turn(ha, glm::quat_cast(mat3(glm::normalize(vec3((*hand)[0])), glm::normalize(vec3((*hand)[1])), glm::normalize(vec3((*hand)[2])))));
        else Turn(ha, Hang(T - E, fwd));
    }

    // legs: feet stay planted, and step when you've moved away from them (up and down stairs, along slopes)
    for (int side = 0; includeLegs && side < 2; ++side) {
        Brick* hip = m_j[side == 0 ? LHip : RHip];
        Brick* knee = m_j[side == 0 ? LKnee : RKnee];
        Brick* foot = m_j[side == 0 ? LFoot : RFoot];
        Foot& f = m_feet[side];
        vec3 Hp = hip->WorldPosition();
        vec3 home(Hp.x, 0.0f, Hp.z);
        home.y = Ground(home);
        vec3 flatDiff(home.x - f.planted.x, 0.0f, home.z - f.planted.z);
        bool otherStepping = m_feet[1 - side].t < 1.0f;
        if (glm::length(flatDiff) > 1.5f) { f.planted = home; f.planted.y = Ground(home, &f.normal); f.t = 1.0f; }   // teleported: just put it there
        else if (f.t >= 1.0f && !otherStepping && (glm::length(flatDiff) > stepDistance || std::fabs(home.y - f.planted.y) > 0.25f)) {
            f.from = f.planted;
            f.to = home + flatDiff * 0.3f;                                  // a little past: the next step comes later
            f.to.y = Ground(f.to, &f.normal);
            f.t = 0.0f;
        }
        vec3 at = f.planted;
        if (f.t < 1.0f) {
            f.t = std::min(1.0f, f.t + dt / std::max(stepTime, 0.05f));
            float e = f.t * f.t * (3.0f - 2.0f * f.t);
            at = glm::mix(f.from, f.to, e) + up * (std::sin(f.t * 3.14159265f) * 0.08f);
            if (f.t >= 1.0f) f.planted = f.to;
        }
        vec3 ankle = at + up * 0.05f;
        vec3 K = TwoBone(Hp, ankle, m_thigh, m_shin, Hp + fwd * 0.6f);   // knees forward
        Turn(hip, Hang(K - Hp, fwd));
        Turn(knee, Hang(ankle - K, fwd));
        // the foot lies on the floor: tilted along a slope (a little at most - a foot can only bend so far)
        vec3 n = f.normal;
        float tilt = std::acos(std::clamp(n.y, -1.0f, 1.0f));
        quat lie = tilt > 1e-3f ? glm::angleAxis(std::min(tilt, glm::radians(35.0f)), glm::normalize(glm::cross(up, n))) : quat(1, 0, 0, 0);
        Turn(foot, lie * body);
    }
}

REGISTER_COMPONENT(VRBody, "VR/VR Body")

} // namespace BE
