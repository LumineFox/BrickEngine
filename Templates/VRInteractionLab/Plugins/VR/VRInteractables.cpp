// VRInteractables.cpp - Interactive Button, Slider, Grabbable, Snapper, Snap Receiver (see VR.h).
#include "VR/VRInteractables.h"
#include <algorithm>
#include <cmath>

namespace BE {

namespace {
    mat4 ParentWorld(const Brick* b) { return b->GetParent() ? b->GetParent()->WorldMatrix() : mat4(1.0f); }
    vec3 WorldScale(const Brick* b)
    {
        mat4 w = b->WorldMatrix();
        return vec3(glm::length(vec3(w[0])), glm::length(vec3(w[1])), glm::length(vec3(w[2])));
    }
    mat4 HandPose(const VR::Interactor& it) { return glm::translate(mat4(1.0f), it.grabPoint) * glm::toMat4(it.grabRot); }
    // closest point on the line a-b to the ray (desktop: dragging along a track)
    vec3 ClosestOnLineToRay(const vec3& a, const vec3& b, const vec3& o, const vec3& d)
    {
        vec3 u = b - a, w = a - o;
        float A = glm::dot(u, u), B = glm::dot(u, d), C = glm::dot(d, d), D = glm::dot(u, w), E = glm::dot(d, w);
        float den = A * C - B * B;
        float s = std::fabs(den) < 1e-6f ? 0.0f : (B * E - C * D) / den;
        return a + u * std::clamp(s, 0.0f, 1.0f);
    }
    // a free interactor that starts grabbing this brick now
    VR::Interactor* StartsGrabbing(Brick* b, float reach)
    {
        for (VR::Interactor& it : VR::Interactors()) {
            if (!it.active || !it.grabStarted || it.held) continue;
            if (it.ray) { if (it.hover && VR::IsPartOf(it.hover, b)) return &it; continue; }
            if (glm::distance(it.grabPoint, b->WorldPosition()) <= reach) return &it;
        }
        return nullptr;
    }
}

// =============================================================================
//  Interactive Button
// =============================================================================
void InteractiveButton::Reflect(Reflector& r)
{
    r.Enum("Mode", mode, { "Momentary", "Toggle" });
    r.Field("Press Depth", pressDepth, Range(0.002f, 0.05f));
    r.Field("Buzz", buzz, Range(0.0f, 1.0f));
    r.Field("On", on);
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("Press it with a fingertip, or click it in desktop mode. The cap (this brick) moves down along its -Y. "
               "Lua: OnPressed(), OnReleased(), OnToggled(on).");
}

void InteractiveButton::Start() { m_rest = transform().position; }

void InteractiveButton::Update(float)
{
    Brick* b = GetBrick();
    mat4 rest = ParentWorld(b) * TRS(m_rest, transform().rotation, vec3(1.0f));
    mat4 toRest = glm::inverse(rest);
    vec3 half = transform().scale * 0.5f;
    float depth = 0.0f;
    int who = -1;
    for (VR::Interactor& it : VR::Interactors()) {
        if (!it.active) continue;
        if (it.ray) {                                            // the mouse: click and hold
            if (it.grabStarted && it.hover && VR::IsPartOf(it.hover, b)) m_mouse = true;
            if (!it.grabbing) m_mouse = false;
            if (m_mouse) { depth = pressDepth; who = it.id; }
            continue;
        }
        vec3 p = vec3(toRest * vec4(it.tip, 1.0f));              // the fingertip, in the button's own space
        const float edge = 0.012f;
        if (std::fabs(p.x) > half.x + edge || std::fabs(p.z) > half.z + edge) continue;
        if (p.y > half.y + 0.004f || p.y < half.y - pressDepth - 0.05f) continue;
        float d = std::clamp(half.y + 0.004f - p.y, 0.0f, pressDepth);
        if (d > depth) { depth = d; who = it.id; }
    }
    // a toggled-on button stays a little down
    float shown = std::max(depth, mode == 1 && on ? pressDepth * 0.35f : 0.0f);
    m_depth = shown;
    transform().position = m_rest + EulerToQuat(transform().rotation) * vec3(0.0f, -shown, 0.0f);

    if (!m_pressed && depth >= pressDepth * 0.8f) {
        m_pressed = true;
        if (buzz > 0.0f) VR::Haptic(who, buzz, 0.03f);
        if (mode == 1) { on = !on; VR::CallScripts(b, "OnToggled", { on }); }
        else on = true;
        VR::CallScripts(b, "OnPressed", {});
        if (onChanged) onChanged(on);
    } else if (m_pressed && depth <= pressDepth * 0.4f) {
        m_pressed = false;
        if (mode == 0) { on = false; if (onChanged) onChanged(on); }
        if (buzz > 0.0f) VR::Haptic(who, buzz * 0.4f, 0.02f);
        VR::CallScripts(b, "OnReleased", {});
    }
}

REGISTER_COMPONENT(InteractiveButton, "VR/Interactive Button")

// =============================================================================
//  Slider
// =============================================================================
void Slider::Reflect(Reflector& r)
{
    r.Field("Length", length);
    r.Field("Min Value", minValue);
    r.Field("Max Value", maxValue);
    r.Field("Value", value);
    r.Field("Notches", notches, Tooltip("0 = slides freely; 2 or more = that many stops, with a buzz at each"));
    r.Field("Grab Radius", grabRadius);
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("This brick is the knob: grab it and slide it along its own X axis (click and drag in desktop mode). "
               "Where it sits when Play starts is Value. Lua: OnValueChanged(value), OnNotch(index).");
}

float Slider::Fraction() const
{
    return maxValue != minValue ? std::clamp((value - minValue) / (maxValue - minValue), 0.0f, 1.0f) : 0.0f;
}

void Slider::Start()
{
    vec3 axis = EulerToQuat(transform().rotation) * vec3(1, 0, 0);
    m_center = transform().position - axis * (Fraction() - 0.5f) * length;   // the knob starts at Value
}

void Slider::Place(float t)
{
    vec3 axis = EulerToQuat(transform().rotation) * vec3(1, 0, 0);
    transform().position = m_center + axis * (t - 0.5f) * length;
}

void Slider::Update(float)
{
    Brick* b = GetBrick();
    if (m_holder < 0) {
        if (VR::Interactor* it = StartsGrabbing(b, grabRadius + glm::compMax(WorldScale(b)) * 0.5f)) {
            m_holder = it->id;
            it->held = b;
            VR::Haptic(it->id, 0.2f, 0.02f);
        }
    }
    VR::Interactor* it = VR::GetInteractor(m_holder);
    if (m_holder >= 0 && (!it || !it->active || !it->grabbing)) {   // let go
        if (it && it->held == b) it->held = nullptr;
        m_holder = -1;
        return;
    }
    if (m_holder < 0) return;
    mat4 parent = ParentWorld(b);
    vec3 axis = EulerToQuat(transform().rotation) * vec3(1, 0, 0);
    vec3 a = vec3(parent * vec4(m_center - axis * length * 0.5f, 1.0f)), c = vec3(parent * vec4(m_center + axis * length * 0.5f, 1.0f));
    vec3 point = it->ray ? ClosestOnLineToRay(a, c, it->rayOrigin, it->rayDir) : it->grabPoint;
    float len2 = glm::dot(c - a, c - a);
    float t = len2 > 0.0f ? std::clamp(glm::dot(point - a, c - a) / len2, 0.0f, 1.0f) : 0.0f;
    if (notches >= 2) {
        int n = (int)std::lround(t * (float)(notches - 1));
        t = (float)n / (float)(notches - 1);
        if (n != m_notch) {
            if (m_notch >= 0) { VR::Haptic(m_holder, 0.35f, 0.02f); VR::CallScripts(b, "OnNotch", { n + 1 }); }
            m_notch = n;
        }
    }
    Place(t);
    float v = minValue + t * (maxValue - minValue);
    if (std::fabs(v - value) > 1e-4f) {
        value = v;
        VR::CallScripts(b, "OnValueChanged", { value });
        if (onChanged) onChanged(value);
    }
}

REGISTER_COMPONENT(Slider, "VR/Slider")

// =============================================================================
//  Grabbable
// =============================================================================
void Grabbable::Reflect(Reflector& r)
{
    r.Field("Grab Radius", grabRadius, Tooltip("How close (around its size) a hand has to be to pick it up"));
    r.Field("Throw Strength", throwStrength, Range(0.0f, 3.0f));
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("Grip (or pinch with hand tracking) to pick it up; hold the left mouse button in desktop mode. "
               "Lua: OnGrabbed(hand), OnDropped(hand) - hand 1 left, 2 right, 3 mouse.");
}

void Grabbable::Update(float)
{
    Brick* b = GetBrick();
    if (heldBy < 0) {
        Snapper* snap = b->GetComponent<Snapper>();
        VR::Interactor* it = StartsGrabbing(b, grabRadius + glm::compMax(WorldScale(b)) * 0.5f);
        if (!it) return;
        heldBy = it->id;
        it->held = b;
        if (snap && snap->SnappedTo()) snap->Unsnap();
        SetHeldLayers(true);
        m_offset = glm::inverse(HandPose(*it)) * b->WorldMatrix();
        if (it->holdInHand) m_offset[3] = vec4(0.0f, 0.0f, 0.0f, 1.0f);   // into the hand: its middle at the hand's grab point
        if (DynamicBone* body = b->GetComponent<DynamicBone>()) {
            m_wasKinematic = body->isKinematic;
            body->isKinematic = true;
            body->velocity = vec3(0.0f);
        }
        VR::Haptic(it->id, 0.25f, 0.03f);
        VR::CallScripts(b, "OnGrabbed", { heldBy + 1 });
        return;
    }
    VR::Interactor* it = VR::GetInteractor(heldBy);
    if (!it || !it->active || !it->grabbing) { Drop(); return; }
    b->SetWorldMatrix(HandPose(*it) * m_offset);
    if (Snapper* snap = b->GetComponent<Snapper>()) snap->WhileHeld();
}

void Grabbable::Drop()
{
    Brick* b = GetBrick();
    VR::Interactor* it = VR::GetInteractor(heldBy);
    int hand = heldBy;
    bool snapped = false;
    if (Snapper* snap = b->GetComponent<Snapper>()) snapped = snap->TrySnap();   // (while still held: desktop snapping uses the ray)
    heldBy = -1;
    SetHeldLayers(false);
    if (it && it->held == b) it->held = nullptr;
    if (DynamicBone* body = b->GetComponent<DynamicBone>(); body && !snapped) {
        body->isKinematic = m_wasKinematic;
        if (!m_wasKinematic && it) body->velocity = it->velocity * throwStrength;
    }
    VR::CallScripts(b, "OnDropped", { hand + 1 });
}

void Grabbable::SetHeldLayers(bool held)
{
    std::vector<Collider*> colliders;
    std::function<void(Brick*)> gather = [&](Brick* x) {
        for (Collider* c : x->GetComponents<Collider>()) colliders.push_back(c);
        for (Brick* child : x->GetChildren()) gather(child);
    };
    gather(GetBrick());
    if (held) {
        m_layers.clear();
        for (Collider* c : colliders) { m_layers.push_back({ c, c->layer }); c->layer = LayerHitbox; }
        return;
    }
    for (Collider* c : colliders)                         // (only the ones it still has)
        for (const auto& l : m_layers) if (l.first == c) c->layer = l.second;
    m_layers.clear();
}

REGISTER_COMPONENT(Grabbable, "VR/Grabbable")

// =============================================================================
//  Snapper + Snap Receiver
// =============================================================================
void Snapper::Reflect(Reflector& r)
{
    r.Field("Tag", tag, Tooltip("Snaps into Snap Receivers with the same Tag"));
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("Needs a Grabbable. Let go of it near a Snap Receiver with the same Tag and it clicks in; pick it up to take it out. "
               "Lua: OnSnapped(receiver), OnUnsnapped(receiver).");
}

SnapReceiver* Snapper::Nearest() const
{
    SnapReceiver* best = nullptr;
    float bestD = 1e9f;
    vec3 me = GetBrick()->WorldPosition();
    // held by the mouse (desktop mode): it's held at a fixed distance, so what counts is where the ray points
    const VR::Interactor* mouse = nullptr;
    if (Grabbable* g = GetBrick()->GetComponent<Grabbable>(); g && g->heldBy == VR::Mouse) mouse = VR::GetInteractor(VR::Mouse);
    for (SnapReceiver* r : Bricks::FindAll<SnapReceiver>()) {
        if (!r->enabled || r->tag != tag || (r->Occupant() && r->Occupant() != GetBrick())) continue;
        vec3 slot = r->GetBrick()->WorldPosition();
        float d = glm::distance(me, slot);
        if (mouse && mouse->ray) {
            float along = glm::dot(slot - mouse->rayOrigin, mouse->rayDir);
            if (along > 0.0f) d = std::min(d, glm::distance(slot, mouse->rayOrigin + mouse->rayDir * along));
        }
        if (d <= r->snapRadius && d < bestD) { best = r; bestD = d; }
    }
    return best;
}

void Snapper::WhileHeld()
{
    if (SnapReceiver* r = Nearest()) r->Preview(GetBrick());
}

bool Snapper::TrySnap()
{
    SnapReceiver* r = Nearest();
    if (!r) return false;
    Brick* b = GetBrick();
    m_receiver = r;
    r->SetOccupant(b);
    if (DynamicBone* body = b->GetComponent<DynamicBone>()) { body->isKinematic = true; body->velocity = vec3(0.0f); }
    Update(0.0f);                                            // into place now
    for (int h = 0; h < 2; ++h) VR::Haptic(h, 0.6f, 0.06f);
    VR::CallScripts(b, "OnSnapped", { r->GetBrick() });
    VR::CallScripts(r->GetBrick(), "OnSnapped", { b });
    return true;
}

void Snapper::Unsnap()
{
    if (!m_receiver) return;
    SnapReceiver* r = m_receiver;
    m_receiver = nullptr;
    r->SetOccupant(nullptr);
    VR::CallScripts(GetBrick(), "OnUnsnapped", { r->GetBrick() });
    VR::CallScripts(r->GetBrick(), "OnUnsnapped", { GetBrick() });
}

void Snapper::Update(float)
{
    if (!m_receiver) return;
    Brick* b = GetBrick();
    mat4 slot = m_receiver->GetBrick()->WorldMatrix();
    vec3 scale = WorldScale(b), slotScale = WorldScale(m_receiver->GetBrick());
    mat4 m = slot * glm::scale(mat4(1.0f), scale / glm::max(slotScale, vec3(1e-6f)));   // the slot's place + turn, the snapper's size
    b->SetWorldMatrix(m);
}

void Snapper::OnDestroy()
{
    // (a slot that went first has already let go of us: Forget)
    if (m_receiver && m_receiver->Occupant() == GetBrick()) m_receiver->SetOccupant(nullptr);
    m_receiver = nullptr;
}

REGISTER_COMPONENT(Snapper, "VR/Snapper")

void SnapReceiver::Reflect(Reflector& r)
{
    r.Field("Tag", tag);
    r.Field("Snap Radius", snapRadius);
    r.Field("Show Preview", showPreview);
    r.Field("Occupied", occupied);
    if (!r.IsLoading() && !r.IsSaving())
        r.Info("A Snapper with the same Tag let go within Snap Radius takes this brick's position and rotation. "
               "Lua: OnSnapped(snapper), OnUnsnapped(snapper).");
}

void SnapReceiver::SetOccupant(Brick* snapper)
{
    m_occupant = snapper;
    occupied = snapper != nullptr;
}

void SnapReceiver::Preview(Brick* snapper)
{
    if (!showPreview || !snapper || !GetScene()) return;
    Brick* preview = PreviewBrick();
    if (!preview) {                                          // a see-through copy of the snapper's shape
        int shape = 0;
        if (MeshRenderer* mr = snapper->GetComponent<MeshRenderer>()) shape = mr->shape <= 3 ? mr->shape : 0;
        preview = Bricks::SpawnShape((Bricks::Shape)shape, GetBrick()->WorldPosition(), vec4(0.4f, 0.9f, 1.0f, 1.0f), false);
        if (!preview) return;
        preview->name = "Snap Preview";
        Materials::SetBlendMode(preview, Materials::Transparent);
        Materials::SetOpacity(preview, 0.35f);
        if (auto* mr = preview->GetComponent<MeshRenderer>()) mr->castShadows = false;
        m_previewId = preview->id;
    }
    mat4 slot = GetBrick()->WorldMatrix();
    vec3 scale = WorldScale(snapper), slotScale = WorldScale(GetBrick());
    preview->SetWorldMatrix(slot * glm::scale(mat4(1.0f), scale / glm::max(slotScale, vec3(1e-6f))));
    preview->active = true;
    m_previewTime = GetScene()->Time();
}

Brick* SnapReceiver::PreviewBrick() const { return m_previewId && GetScene() ? GetScene()->Find(m_previewId) : nullptr; }

void SnapReceiver::Update(float)
{
    if (!m_previewId) return;
    if (Brick* preview = PreviewBrick()) {
        if (preview->active && (GetScene()->Time() - m_previewTime > 0.1f || m_occupant)) preview->active = false;
    } else m_previewId = 0;
}

void SnapReceiver::OnDestroy()
{
    if (m_occupant)                                          // the snapped thing stays where it is, free again
        if (Snapper* s = m_occupant->GetComponent<Snapper>(); s && s->SnappedTo() == this) s->Forget();
    m_occupant = nullptr;
    if (Brick* preview = PreviewBrick()) GetScene()->DestroyBrick(preview);
    m_previewId = 0;
}

// When a brick goes away, no hand may keep pointing at it: a script that destroys what you hold (eat the apple),
// a button that removes itself, a level change. (Called while the brick is still there, for it and every child.)
namespace {
class VRInteractorSystem : public SceneSystem {
public:
    const char* Name() const override { return "VR interactors"; }
    void OnBrickDestroyed(Scene&, Brick* b) override
    {
        for (VR::Interactor& it : VR::Interactors()) {
            if (it.held == b) it.held = nullptr;
            if (it.hover == b) it.hover = nullptr;
        }
    }
};
}
REGISTER_SYSTEM(VRInteractorSystem)

REGISTER_COMPONENT(SnapReceiver, "VR/Snap Receiver")

} // namespace BE
