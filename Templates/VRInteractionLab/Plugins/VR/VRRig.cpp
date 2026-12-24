// VRRig.cpp - the VR player: the OpenXR session (through the engine's door, XR/XR.h), the eyes, the hands,
// moving around, and desktop mode when there's no headset.
#include "VR/VRRig.h"
#include "VR/VRBody.h"
#include "VR/VRInteractables.h"
#include "Physics/CharacterController.h"
#include "Rendering/SceneRenderer.h"
#include "Scripting/LuaScript.h"
#include "Graphics/GraphicsDevice.h"
#include "Core/Watchdog.h"
#include <cstring>
#include <cmath>
#include <algorithm>

namespace BE {

// =============================================================================
//  Shared state (VR.h)
// =============================================================================
namespace VR {
    namespace {
        std::vector<Interactor> g_interactors(3);
        VRRig* g_rig = nullptr;
        bool g_headset = false;
        std::function<void(int, float, float)> g_haptic;
    }
    std::vector<Interactor>& Interactors() { return g_interactors; }
    Interactor* GetInteractor(int id) { return id >= 0 && id < (int)g_interactors.size() ? &g_interactors[(size_t)id] : nullptr; }
    void Haptic(int id, float amplitude, float seconds) { if (g_haptic && id != Mouse) g_haptic(id, amplitude, seconds); }
    bool InHeadset()   { return g_headset; }
    bool DesktopMode() { return g_rig && !g_headset; }

    void CallScripts(Brick* b, const char* fn, const std::vector<BE::FieldValue>& args)
    {
        if (!b) return;
        for (LuaScript* s : b->GetComponents<LuaScript>())
            if (s->enabled && s->HasFunction(fn)) s->CallFunction(fn, args);
    }
    bool IsPartOf(const Brick* hit, const Brick* b)
    {
        for (const Brick* p = hit; p; p = p->GetParent()) if (p == b) return true;
        return false;
    }
}

namespace {
    mat4 PoseMatrix(const XrPosef& p)
    {
        quat q(p.orientation.w, p.orientation.x, p.orientation.y, p.orientation.z);
        return glm::translate(mat4(1.0f), vec3(p.position.x, p.position.y, p.position.z)) * glm::toMat4(q);
    }
    mat4 Unscaled(const mat4& m)                    // the rig's position + rotation, without its scale
    {
        mat4 r(1.0f);
        for (int c = 0; c < 3; ++c) r[c] = vec4(glm::normalize(vec3(m[c])), 0.0f);
        r[3] = m[3];
        return r;
    }
    void SetLocal(Brick* b, const mat4& local)      // a child's local transform from a matrix (no scale)
    {
        if (!b) return;
        b->transform.position = vec3(local[3]);
        b->transform.rotation = QuatToEuler(glm::quat_cast(mat3(local)));
    }
}

// =============================================================================
//  The OpenXR session
// =============================================================================
#define BE_XR_FUNCTIONS(X) \
    X(xrCreateSession) X(xrDestroySession) X(xrBeginSession) X(xrEndSession) X(xrRequestExitSession) X(xrPollEvent) \
    X(xrEnumerateReferenceSpaces) X(xrCreateReferenceSpace) X(xrDestroySpace) X(xrLocateSpace) \
    X(xrEnumerateViewConfigurationViews) X(xrEnumerateSwapchainFormats) X(xrCreateSwapchain) X(xrDestroySwapchain) \
    X(xrEnumerateSwapchainImages) X(xrAcquireSwapchainImage) X(xrWaitSwapchainImage) X(xrReleaseSwapchainImage) \
    X(xrWaitFrame) X(xrBeginFrame) X(xrEndFrame) X(xrLocateViews) \
    X(xrStringToPath) X(xrCreateActionSet) X(xrDestroyActionSet) X(xrCreateAction) X(xrSuggestInteractionProfileBindings) \
    X(xrAttachSessionActionSets) X(xrSyncActions) X(xrGetActionStateFloat) X(xrGetActionStateVector2f) \
    X(xrGetActionStateBoolean) X(xrGetActionStatePose) X(xrCreateActionSpace) X(xrApplyHapticFeedback) \
    X(xrGetCurrentInteractionProfile)

struct VRRig::Session {
#define BE_XR_DECLARE(name) PFN_##name name = nullptr;
    BE_XR_FUNCTIONS(BE_XR_DECLARE)
#undef BE_XR_DECLARE
    PFN_xrCreateHandTrackerEXT xrCreateHandTrackerEXT = nullptr;
    PFN_xrDestroyHandTrackerEXT xrDestroyHandTrackerEXT = nullptr;
    PFN_xrLocateHandJointsEXT xrLocateHandJointsEXT = nullptr;

    XrInstance instance = XR_NULL_HANDLE;
    XrSession session = XR_NULL_HANDLE;
    XrSpace space = XR_NULL_HANDLE, viewSpace = XR_NULL_HANDLE;
    bool stage = false;
    float floorOffset = 0.0f;                       // LOCAL space: lifts the head to eye height (no floor known)
    bool floorSet = false;
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false, exiting = false;
    int64_t format = 0;

    struct Eye {
        XrSwapchain swapchain = XR_NULL_HANDLE;
        int width = 0, height = 0;
        std::vector<uint8_t> images;               // XrSwapchainImage*KHR array (OpenGL or Vulkan)
        uint32_t imageCount = 0;
        Framebuffer fb;
        XrView view { XR_TYPE_VIEW };
    } eyes[2];

    XrActionSet actionSet = XR_NULL_HANDLE;
    XrAction gripPose = XR_NULL_HANDLE, aimPose = XR_NULL_HANDLE, grip = XR_NULL_HANDLE, trigger = XR_NULL_HANDLE,
             stick = XR_NULL_HANDLE, primary = XR_NULL_HANDLE, secondary = XR_NULL_HANDLE, haptic = XR_NULL_HANDLE;
    XrPath handPath[2] { XR_NULL_PATH, XR_NULL_PATH };
    XrSpace gripSpace[2] { XR_NULL_HANDLE, XR_NULL_HANDLE }, aimSpace[2] { XR_NULL_HANDLE, XR_NULL_HANDLE };
    XrHandTrackerEXT tracker[2] { XR_NULL_HANDLE, XR_NULL_HANDLE };

    struct HandInput {
        bool pose = false, controller = false, tracked = false;   // tracked = hand tracking
        mat4 grip { 1.0f }, aim { 1.0f };          // tracking space
        float grab = 0.0f, trigger = 0.0f;
        vec2 stick { 0.0f };
        bool primary = false, secondary = false;
        XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT] {};
    } hands[2];

    template<class F> void Load(F& fn, const char* name)
    {
        PFN_xrVoidFunction f = nullptr;
        XR::GetProcAddr()(instance, name, &f);
        fn = reinterpret_cast<F>(f);
    }
    XrPath Path(const char* s) { XrPath p = XR_NULL_PATH; xrStringToPath(instance, s, &p); return p; }

    bool Start(std::string& why, float renderScale);
    void Stop();
    bool PollEvents();                              // false: the session ended
    void ReadInput();
    void Buzz(int hand, float amplitude, float seconds);
};

bool VRRig::Session::Start(std::string& why, float renderScale)
{
    instance = XR::Instance();
#define BE_XR_LOAD(name) Load(name, #name); if (!name) { why = std::string("the VR runtime has no ") + #name; return false; }
    BE_XR_FUNCTIONS(BE_XR_LOAD)
#undef BE_XR_LOAD
    auto fail = [&](const char* what, XrResult r) { why = std::string(what) + " failed (" + XR::ResultName(r) + ")"; return false; };

    XrSessionCreateInfo sci { XR_TYPE_SESSION_CREATE_INFO };
    sci.next = XR::GraphicsBinding();
    sci.systemId = XR::System();
    if (!sci.next) { why = "the GPU isn't set up for VR"; return false; }
    if (XrResult r = xrCreateSession(instance, &sci, &session); XR_FAILED(r)) return fail("Starting the headset session", r);

    // where we are: STAGE (the floor of your play area) if the runtime has it, else LOCAL (where you started)
    uint32_t n = 0;
    xrEnumerateReferenceSpaces(session, 0, &n, nullptr);
    std::vector<XrReferenceSpaceType> types(n);
    xrEnumerateReferenceSpaces(session, n, &n, types.data());
    stage = std::find(types.begin(), types.end(), XR_REFERENCE_SPACE_TYPE_STAGE) != types.end();
    XrReferenceSpaceCreateInfo rs { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
    rs.poseInReferenceSpace.orientation.w = 1.0f;
    rs.referenceSpaceType = stage ? XR_REFERENCE_SPACE_TYPE_STAGE : XR_REFERENCE_SPACE_TYPE_LOCAL;
    if (XrResult r = xrCreateReferenceSpace(session, &rs, &space); XR_FAILED(r)) return fail("Making the play space", r);
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    xrCreateReferenceSpace(session, &rs, &viewSpace);

    // one swapchain per eye
    uint32_t viewCount = 0;
    xrEnumerateViewConfigurationViews(instance, XR::System(), XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &viewCount, nullptr);
    std::vector<XrViewConfigurationView> views(viewCount, { XR_TYPE_VIEW_CONFIGURATION_VIEW });
    xrEnumerateViewConfigurationViews(instance, XR::System(), XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, viewCount, &viewCount, views.data());
    if (viewCount < 2) { why = "the headset doesn't have two eyes (stereo) to show"; return false; }
    xrEnumerateSwapchainFormats(session, 0, &n, nullptr);
    std::vector<int64_t> formats(n);
    xrEnumerateSwapchainFormats(session, n, &n, formats.data());
    format = XR::PickSwapchainFormat(formats);
    for (int e = 0; e < 2; ++e) {
        Eye& eye = eyes[e];
        float scale = std::clamp(renderScale, 0.25f, 2.0f);
        eye.width  = std::clamp((int)(views[(size_t)e].recommendedImageRectWidth * scale), 64, (int)views[(size_t)e].maxImageRectWidth);
        eye.height = std::clamp((int)(views[(size_t)e].recommendedImageRectHeight * scale), 64, (int)views[(size_t)e].maxImageRectHeight);
        XrSwapchainCreateInfo ci { XR_TYPE_SWAPCHAIN_CREATE_INFO };
        ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        ci.format = format;
        ci.sampleCount = 1;
        ci.width = (uint32_t)eye.width;
        ci.height = (uint32_t)eye.height;
        ci.faceCount = 1;
        ci.arraySize = 1;
        ci.mipCount = 1;
        if (XrResult r = xrCreateSwapchain(session, &ci, &eye.swapchain); XR_FAILED(r)) return fail("Making the eye pictures", r);
        xrEnumerateSwapchainImages(eye.swapchain, 0, &eye.imageCount, nullptr);
        size_t stride = XR::SwapchainImageSize();
        eye.images.assign(stride * eye.imageCount, 0);
        for (uint32_t i = 0; i < eye.imageCount; ++i) {
            auto* header = (XrSwapchainImageBaseHeader*)(eye.images.data() + stride * i);
            header->type = XR::SwapchainImageType();
        }
        xrEnumerateSwapchainImages(eye.swapchain, eye.imageCount, &eye.imageCount, (XrSwapchainImageBaseHeader*)eye.images.data());
    }

    // input: the same actions on every controller the runtime knows
    XrActionSetCreateInfo as { XR_TYPE_ACTION_SET_CREATE_INFO };
    std::strcpy(as.actionSetName, "brick");
    std::strcpy(as.localizedActionSetName, "Brick Engine VR");
    if (XrResult r = xrCreateActionSet(instance, &as, &actionSet); XR_FAILED(r)) return fail("Making the controller actions", r);
    handPath[0] = Path("/user/hand/left");
    handPath[1] = Path("/user/hand/right");
    auto action = [&](XrAction& a, const char* name, const char* label, XrActionType type) {
        XrActionCreateInfo ci { XR_TYPE_ACTION_CREATE_INFO };
        std::strcpy(ci.actionName, name);
        std::strcpy(ci.localizedActionName, label);
        ci.actionType = type;
        ci.countSubactionPaths = 2;
        ci.subactionPaths = handPath;
        xrCreateAction(actionSet, &ci, &a);
    };
    action(gripPose, "grip_pose", "Hand", XR_ACTION_TYPE_POSE_INPUT);
    action(aimPose, "aim_pose", "Pointer", XR_ACTION_TYPE_POSE_INPUT);
    action(grip, "grab", "Grab", XR_ACTION_TYPE_FLOAT_INPUT);
    action(trigger, "trigger", "Trigger", XR_ACTION_TYPE_FLOAT_INPUT);
    action(stick, "stick", "Move / turn", XR_ACTION_TYPE_VECTOR2F_INPUT);
    action(primary, "primary", "Primary button", XR_ACTION_TYPE_BOOLEAN_INPUT);
    action(secondary, "secondary", "Secondary button", XR_ACTION_TYPE_BOOLEAN_INPUT);
    action(haptic, "haptic", "Buzz", XR_ACTION_TYPE_VIBRATION_OUTPUT);

    struct Bind { XrAction a; const char* path; };
    auto suggest = [&](const char* profile, const std::vector<Bind>& binds) {
        std::vector<XrActionSuggestedBinding> b;
        for (const Bind& x : binds) {
            for (const char* hand : { "left", "right" }) {
                std::string p = std::string("/user/hand/") + hand + "/input/" + x.path;
                if (x.a == haptic) p = std::string("/user/hand/") + hand + "/output/haptic";
                if (std::string(x.path).rfind("x/", 0) == 0 || std::string(x.path).rfind("y/", 0) == 0) { if (std::string(hand) == "right") continue; }
                if (std::string(x.path).rfind("a/", 0) == 0 || std::string(x.path).rfind("b/", 0) == 0) { if (std::string(hand) == "left" && std::string(profile).find("oculus") != std::string::npos) continue; }
                XrPath path = XR_NULL_PATH;
                if (XR_FAILED(xrStringToPath(instance, p.c_str(), &path))) continue;
                b.push_back({ x.a, path });
            }
        }
        XrInteractionProfileSuggestedBinding s { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
        s.interactionProfile = Path(profile);
        s.countSuggestedBindings = (uint32_t)b.size();
        s.suggestedBindings = b.data();
        if (XrResult r = xrSuggestInteractionProfileBindings(instance, &s); XR_FAILED(r))
            Log::Info("VR: no bindings for %s (%s)", profile, XR::ResultName(r).c_str());
    };
    const Bind poses[] = { { gripPose, "grip/pose" }, { aimPose, "aim/pose" }, { haptic, "" } };
    std::vector<Bind> common(std::begin(poses), std::end(poses));
    auto with = [&](std::vector<Bind> extra) { extra.insert(extra.end(), common.begin(), common.end()); return extra; };
    suggest("/interaction_profiles/khr/simple_controller", with({ { trigger, "select/click" }, { grip, "select/click" }, { secondary, "menu/click" } }));
    suggest("/interaction_profiles/oculus/touch_controller", with({ { grip, "squeeze/value" }, { trigger, "trigger/value" }, { stick, "thumbstick" },
                                                                     { primary, "x/click" }, { secondary, "y/click" }, { primary, "a/click" }, { secondary, "b/click" } }));
    suggest("/interaction_profiles/valve/index_controller", with({ { grip, "squeeze/value" }, { trigger, "trigger/value" }, { stick, "thumbstick" },
                                                                    { primary, "a/click" }, { secondary, "b/click" } }));
    suggest("/interaction_profiles/htc/vive_controller", with({ { grip, "squeeze/click" }, { trigger, "trigger/value" }, { stick, "trackpad" },
                                                                 { secondary, "menu/click" } }));
    suggest("/interaction_profiles/microsoft/motion_controller", with({ { grip, "squeeze/click" }, { trigger, "trigger/value" }, { stick, "thumbstick" },
                                                                          { secondary, "menu/click" } }));
    XrSessionActionSetsAttachInfo at { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
    at.countActionSets = 1;
    at.actionSets = &actionSet;
    if (XrResult r = xrAttachSessionActionSets(session, &at); XR_FAILED(r)) return fail("Attaching the controller actions", r);
    for (int h = 0; h < 2; ++h) {
        XrActionSpaceCreateInfo sc { XR_TYPE_ACTION_SPACE_CREATE_INFO };
        sc.poseInActionSpace.orientation.w = 1.0f;
        sc.subactionPath = handPath[h];
        sc.action = gripPose;
        xrCreateActionSpace(session, &sc, &gripSpace[h]);
        sc.action = aimPose;
        xrCreateActionSpace(session, &sc, &aimSpace[h]);
    }

    // hand tracking, when the runtime has it (Quest: hands without controllers)
    if (XR::HasExtension(XR_EXT_HAND_TRACKING_EXTENSION_NAME)) {
        Load(xrCreateHandTrackerEXT, "xrCreateHandTrackerEXT");
        Load(xrDestroyHandTrackerEXT, "xrDestroyHandTrackerEXT");
        Load(xrLocateHandJointsEXT, "xrLocateHandJointsEXT");
        // only if this headset really tracks hands
        XrSystemHandTrackingPropertiesEXT ht { XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT };
        XrSystemProperties sp { XR_TYPE_SYSTEM_PROPERTIES };
        sp.next = &ht;
        PFN_xrGetSystemProperties getProps = nullptr;
        Load(getProps, "xrGetSystemProperties");
        bool supported = getProps && XR_SUCCEEDED(getProps(instance, XR::System(), &sp)) && ht.supportsHandTracking;
        if (supported && xrCreateHandTrackerEXT && xrLocateHandJointsEXT)
            for (int h = 0; h < 2; ++h) {
                XrHandTrackerCreateInfoEXT hc { XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT };
                hc.hand = h == 0 ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT;
                hc.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
                if (XR_FAILED(xrCreateHandTrackerEXT(session, &hc, &tracker[h]))) tracker[h] = XR_NULL_HANDLE;
            }
    }
    Log::Info("VR: session started - %dx%d per eye, %s space%s", eyes[0].width, eyes[0].height, stage ? "STAGE (floor)" : "LOCAL",
              tracker[0] ? ", hand tracking" : "");
    return true;
}

void VRRig::Session::Stop()
{
    if (!session) return;
    for (int h = 0; h < 2; ++h) {
        if (tracker[h] && xrDestroyHandTrackerEXT) xrDestroyHandTrackerEXT(tracker[h]);
        if (gripSpace[h]) xrDestroySpace(gripSpace[h]);
        if (aimSpace[h]) xrDestroySpace(aimSpace[h]);
    }
    for (Eye& e : eyes) if (e.swapchain) xrDestroySwapchain(e.swapchain);
    if (viewSpace) xrDestroySpace(viewSpace);
    if (space) xrDestroySpace(space);
    if (running) xrEndSession(session);
    if (actionSet) xrDestroyActionSet(actionSet);
    xrDestroySession(session);
    session = XR_NULL_HANDLE;
    running = false;
}

bool VRRig::Session::PollEvents()
{
    XrEventDataBuffer ev { XR_TYPE_EVENT_DATA_BUFFER };
    while (xrPollEvent(instance, &ev) == XR_SUCCESS) {
        if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            state = ((XrEventDataSessionStateChanged*)&ev)->state;
            if (state == XR_SESSION_STATE_READY && !running) {
                XrSessionBeginInfo bi { XR_TYPE_SESSION_BEGIN_INFO };
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                if (XR_SUCCEEDED(xrBeginSession(session, &bi))) { running = true; Log::Info("VR: the headset shows the game"); }
            } else if (state == XR_SESSION_STATE_STOPPING && running) {
                xrEndSession(session);
                running = false;
            } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                exiting = true;
            }
        } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            exiting = true;
        }
        ev = { XR_TYPE_EVENT_DATA_BUFFER };
    }
    return !exiting;
}

void VRRig::Session::ReadInput()
{
    XrActiveActionSet active { actionSet, XR_NULL_PATH };
    XrActionsSyncInfo sync { XR_TYPE_ACTIONS_SYNC_INFO };
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    xrSyncActions(session, &sync);
    for (int h = 0; h < 2; ++h) {
        HandInput& in = hands[h];
        XrActionStateGetInfo gi { XR_TYPE_ACTION_STATE_GET_INFO };
        gi.subactionPath = handPath[h];
        XrActionStateFloat f { XR_TYPE_ACTION_STATE_FLOAT };
        gi.action = grip;    in.grab = XR_SUCCEEDED(xrGetActionStateFloat(session, &gi, &f)) && f.isActive ? f.currentState : 0.0f;
        f = { XR_TYPE_ACTION_STATE_FLOAT };
        gi.action = trigger; in.trigger = XR_SUCCEEDED(xrGetActionStateFloat(session, &gi, &f)) && f.isActive ? f.currentState : 0.0f;
        XrActionStateVector2f v { XR_TYPE_ACTION_STATE_VECTOR2F };
        gi.action = stick;   in.stick = XR_SUCCEEDED(xrGetActionStateVector2f(session, &gi, &v)) && v.isActive ? vec2(v.currentState.x, v.currentState.y) : vec2(0.0f);
        XrActionStateBoolean b { XR_TYPE_ACTION_STATE_BOOLEAN };
        gi.action = primary;   in.primary = XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &b)) && b.isActive && b.currentState;
        b = { XR_TYPE_ACTION_STATE_BOOLEAN };
        gi.action = secondary; in.secondary = XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &b)) && b.isActive && b.currentState;
        XrActionStatePose p { XR_TYPE_ACTION_STATE_POSE };
        gi.action = gripPose;
        in.controller = XR_SUCCEEDED(xrGetActionStatePose(session, &gi, &p)) && p.isActive;
        // a controller held = the runtime gives a controller profile for that hand (hands-only Quest gives none, or hand_interaction)
        XrInteractionProfileState ps { XR_TYPE_INTERACTION_PROFILE_STATE };
        if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(session, handPath[h], &ps)) && ps.interactionProfile == XR_NULL_PATH) in.controller = false;
    }
}

void VRRig::Session::Buzz(int hand, float amplitude, float seconds)
{
    if (!running || hand < 0 || hand > 1) return;
    XrHapticVibration vib { XR_TYPE_HAPTIC_VIBRATION };
    vib.amplitude = std::clamp(amplitude, 0.0f, 1.0f);
    vib.duration = (XrDuration)(seconds * 1e9);
    vib.frequency = XR_FREQUENCY_UNSPECIFIED;
    XrHapticActionInfo hi { XR_TYPE_HAPTIC_ACTION_INFO };
    hi.action = haptic;
    hi.subactionPath = handPath[hand];
    xrApplyHapticFeedback(session, &hi, (const XrHapticBaseHeader*)&vib);
}

// =============================================================================
//  VR Rig
// =============================================================================
VRRig::~VRRig() { OnDestroy(); }

void VRRig::Reflect(Reflector& r)
{
    r.Header("Moving");
    r.Field("Move Speed", moveSpeed, Tooltip("Metres per second: left stick (desktop: WASD). 0 = no walking from the controller: "
                                             "an arm-swing game (like Gorilla Tag) moves the rig from its own script"));
    r.Enum("Turning", turnMode, { "Snap", "Smooth" });
    if (turnMode == 0 || r.IsLoading() || r.IsSaving()) r.Field("Snap Angle", snapAngle, Range(5.0f, 90.0f));
    if (turnMode == 1 || r.IsLoading() || r.IsSaving()) r.Field("Turn Speed", turnSpeed, Range(10.0f, 360.0f));
    r.Field("Teleport", teleport, Tooltip("Push the right stick forward, aim at the floor, let go"));
    r.Field("Teleport Range", teleportRange);
    r.Field("Jumping", jumping, Tooltip("A / X button on the controllers, Space on the desktop. Needs a Character Controller with gravity"));
    if (jumping || r.IsLoading() || r.IsSaving()) r.Field("Jump Height", jumpHeight, Range(0.1f, 5.0f));
    r.Header("Desktop mode (no headset)");
    r.Enum("Look", desktopLook, { "First Person", "Mouse Pointer" });
    r.Field("Eye Height", eyeHeight);
    r.Field("Mouse Look", mouseLook, Tooltip("Degrees per pixel the mouse moves (Mouse Pointer: while the right button is held)"));
    r.Field("Reach", reach, Tooltip("How far the hand reaches for things (metres)"));
    r.Field("Smooth Steps", smoothSteps, Tooltip("The view glides up and down stairs instead of jumping a step at a time"));
    r.Header("Headset");
    r.Field("Render Scale", renderScale, Range(0.25f, 2.0f));
    if (!r.IsLoading() && !r.IsSaving()) {
        r.Info(XR::Status().c_str());
        r.Info("Start the game or the editor with --VR to use a headset (Quest games always do). Without one, Play is desktop "
               "mode. First Person: the mouse looks around (Escape frees the cursor, a click takes it back), WASD walks, "
               "click what the dot points at to pick it up into the hand, click again to let go. Mouse Pointer: hold the "
               "right mouse button to look, the left button grabs what the mouse points at.");
    }
}

Brick* VRRig::Head() const
{
    for (Brick* c : GetBrick()->GetChildren()) if (c->GetComponent<Camera>()) return c;
    return nullptr;
}
VRHand* VRRig::Hand(int side) const
{
    for (Brick* c : GetBrick()->GetChildren()) if (auto* h = c->GetComponent<VRHand>(); h && h->side == side) return h;
    return nullptr;
}

namespace {
    VRBody* FindBody(Brick* b)
    {
        for (Brick* c : b->GetChildren()) {
            if (VRBody* body = c->GetComponent<VRBody>(); body && body->enabled && c->IsActiveInHierarchy()) return body;
            if (VRBody* body = FindBody(c)) return body;
        }
        return nullptr;
    }
    // the wrist of a VR Hand, from the hand's own position (the heel of the palm: the fingers point along -Z)
    vec3 WristOffset(int side) { return vec3(side == 0 ? 0.01f : -0.01f, 0.0f, 0.085f); }
}

// Moves the rig: through its Character Controller when it has one (walls stop it, it climbs steps)
static void MoveRig(Brick* rig, const vec3& motion)
{
    if (CharacterController* cc = rig->GetComponent<CharacterController>(); cc && cc->enabled) cc->Move(motion);
    else rig->transform.position += motion;
}

// The Character Controller's capsule stands where your head is (you walk around your play space) and is as
// tall as you are (ducking makes it shorter)
static void FitCapsule(Brick* rig, Brick* head)
{
    CharacterController* cc = rig->GetComponent<CharacterController>();
    if (!cc || !head) return;
    vec3 h = head->transform.position;
    float height = std::clamp(h.y + 0.12f, 0.8f, 2.2f);
    cc->height = height;
    cc->center = vec3(h.x, height * 0.5f, h.z);
}

void VRRig::Start()
{
    VR::g_rig = this;
    VR::g_headset = false;
    for (auto& i : VR::Interactors()) i = VR::Interactor();
    for (int i = 0; i < 3; ++i) VR::Interactors()[(size_t)i].id = i;
    if (XR::Current() == XR::State::Ready) {
        m_xr = std::make_unique<Session>();
        std::string why;
        if (m_xr->Start(why, renderScale)) {
            VR::g_headset = true;
            Session* s = m_xr.get();
            VR::g_haptic = [s](int hand, float a, float t) { s->Buzz(hand, a, t); };
            m_vsyncBefore = GraphicsDevice::VSyncOn();  // (back on when the headset session ends)
            m_vsyncOff = true;
            GraphicsDevice::ApplyVSync(false);          // the headset sets the pace (xrWaitFrame), not the desktop screen
        } else {
            Log::Warn("VR: %s - desktop mode instead", why.c_str());
            m_xr->Stop();
            m_xr.reset();
            XR::ForceDesktop(why);
        }
    }
    if (!VR::g_headset) {
        if (Brick* head = Head()) { head->transform.position = vec3(0.0f, eyeHeight, 0.0f); head->transform.rotation = vec3(0.0f); }
        Log::Info(desktopLook == 0 ? "VR Rig: desktop mode, first person - the mouse looks, WASD walks, left mouse button grabs, Escape frees the cursor"
                                   : "VR Rig: desktop mode - WASD to walk, hold the right mouse button to look, the left mouse button is your hand");
    }
    m_started = true;
}

void VRRig::OnDestroy()
{
    Input::LockCursor(false);
    if (m_xr) { SceneRenderer::SetMirror(0, 0, 0); m_xr->Stop(); m_xr.reset(); }
    RestoreVSync();
    if (VR::g_rig == this) { VR::g_rig = nullptr; VR::g_headset = false; VR::g_haptic = nullptr; }
}

void VRRig::Update(float dt)
{
    if (!m_started) return;
    if (!VR::g_headset) DesktopUpdate(dt);
    else HeadsetLocomotion(dt);
    FitCapsule(GetBrick(), Head());
}

// Jumping (optional): A / X on the controllers, Space on the desktop - through the Character Controller, so only
// from the ground, and as high as Jump Height under the scene's gravity
void VRRig::TryJump(bool pressed)
{
    bool down = pressed && !m_jumpHeld;
    m_jumpHeld = pressed;
    if (!jumping || !down) return;
    CharacterController* cc = GetBrick()->GetComponent<CharacterController>();
    if (!cc || !cc->enabled || !cc->useGravity || !cc->IsGrounded()) return;
    Scene* scene = GetScene();
    float g = std::fabs((scene ? scene->gravity.y : -9.81f) * cc->gravityScale);
    cc->Jump(std::sqrt(2.0f * std::max(g, 0.1f) * std::max(jumpHeight, 0.0f)));
}

void VRRig::RestoreVSync()
{
    if (!m_vsyncOff) return;
    m_vsyncOff = false;
    GraphicsDevice::ApplyVSync(m_vsyncBefore);
}

void VRRig::TurnAroundHead(float degrees)
{
    Brick* rig = GetBrick();
    Brick* head = Head();
    vec3 pivot = head ? head->WorldPosition() : rig->WorldPosition();
    vec3 before = rig->WorldPosition();
    quat q = glm::angleAxis(glm::radians(degrees), vec3(0, 1, 0));
    rig->transform.rotation.y += degrees;
    rig->SetWorldPosition(pivot + q * (before - pivot));
}

void VRRig::UpdateMarker(bool show, const vec3& at)
{
    Brick* marker = Spawned(m_markerId);
    if (!marker && show) {
        marker = Bricks::SpawnShape(Bricks::Cylinder, at, vec4(0.3f, 0.85f, 1.0f, 1.0f), false);
        if (marker) { marker->name = "Teleport Marker"; marker->transform.scale = vec3(0.6f, 0.02f, 0.6f); m_markerId = marker->id; }
    }
    if (!marker) return;
    marker->active = show;
    if (show) marker->SetWorldPosition(at + vec3(0.0f, 0.01f, 0.0f));
}

// ---- desktop mode: WASD + mouse, the mouse is the right hand ----
void VRRig::DesktopUpdate(float dt)
{
    Brick* rig = GetBrick();
    Brick* head = Head();
    if (!head) return;
    bool firstPerson = desktopLook == 0;
    Input::LockCursor(firstPerson);                              // (the editor / player holds it while the game has input)
    bool locked = firstPerson && Input::CursorLocked();
    if (locked || Input::GetMouseButton(1)) {                    // look around (first person: always; else the right button)
        vec2 d = Input::MouseDelta();
        rig->transform.rotation.y -= d.x * mouseLook;
        m_pitch = std::clamp(m_pitch - d.y * mouseLook, -85.0f, 85.0f);
    }
    // smooth steps: the body steps up or down a stair at once, the view follows it over a moment
    float y = rig->WorldPosition().y;
    CharacterController* cc = rig->GetComponent<CharacterController>();
    if (m_haveLastY && smoothSteps && cc && cc->enabled && cc->IsGrounded() && std::fabs(y - m_lastY) <= cc->stepHeight + 0.05f)
        m_eyeLag = std::clamp(m_eyeLag - (y - m_lastY), -0.6f, 0.6f);
    m_eyeLag *= std::exp(-dt * 14.0f);
    m_lastY = y;
    m_haveLastY = true;
    head->transform.position = vec3(0.0f, eyeHeight + m_eyeLag, 0.0f);
    head->transform.rotation = vec3(m_pitch, 0.0f, 0.0f);
    float yaw = glm::radians(rig->transform.rotation.y);
    vec3 forward(-std::sin(yaw), 0.0f, -std::cos(yaw)), right(std::cos(yaw), 0.0f, -std::sin(yaw));
    vec3 move = forward * Input::Vertical() + right * Input::Horizontal();
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    MoveRig(rig, move * moveSpeed * dt);
    TryJump(Input::GetKey(Key::Space));

    // the mouse hand: a ray from the camera through the mouse (first person: through the middle of the view - the
    // hand never follows the mouse there, not even while the cursor is free)
    VR::Interactor& m = VR::Interactors()[VR::Mouse];
    bool wasGrabbing = m.grabbing;
    mat4 headM = head->WorldMatrix();
    vec2 view = Input::ViewSize();
    Ray ray = firstPerson || view.x <= 0 ? Ray{ head->WorldPosition(), vec3(headM * vec4(0, 0, -1, 0)) }
                                         : Cameras::ScreenPointToRay(head, Input::MousePosition(), view);
    m.active = true;
    m.ray = true;
    m.holdInHand = firstPerson;
    m.rayOrigin = ray.origin;
    m.rayDir = glm::normalize(ray.direction);
    RaycastHit hit;
    bool hitSomething = Physics::Raycast(m.rayOrigin, m.rayDir, reach, hit, true, Physics::Default) &&   // (not your own capsule)
                        (!m.held || !VR::IsPartOf(hit.brick, m.held));
    m.tip = hitSomething ? hit.point : m.rayOrigin + m.rayDir * std::min(0.6f, reach);
    m.hover = hitSomething ? hit.brick : nullptr;
    bool inHand = firstPerson && m.held && m.held->GetComponent<Grabbable>();
    if (firstPerson) {
        // a click picks a thing up into the hand and it stays there; the next click lets go (or throws it).
        // Buttons and sliders: press and hold as usual. While the cursor is free a click only takes it back.
        bool press = locked && Input::GetMouseButtonDown(0), down = locked && Input::GetMouseButton(0);
        if (!inHand) m_sticky = false;
        else if (!m_sticky && wasGrabbing) m_sticky = true;
        if (m_sticky && press) { m_sticky = false; m_swallowClick = true; }
        if (m_swallowClick && !down) m_swallowClick = false;
        m.grab = m_sticky || (down && !m_swallowClick) ? 1.0f : 0.0f;
    } else m.grab = Input::GetMouseButton(0) ? 1.0f : 0.0f;
    m.grabbing = m.grab > 0.5f;
    m.grabStarted = m.grabbing && !wasGrabbing;
    m.grabEnded = !m.grabbing && wasGrabbing;

    // the right hand: first person - low on the right of the view, always the same; mouse pointer - it reaches from
    // your shoulder towards what you point at (an arm's length at most). Either way it stays on its arm: the VR Body's,
    // or (without a body) a forearm from the wrist
    vec3 shoulder = vec3(headM * vec4(0.19f, -0.2f, 0.1f, 1.0f));
    mat4 handM;
    if (firstPerson) {
        vec3 rest(0.17f, -0.2f, -0.36f), aim = glm::normalize(vec3(0.0f, 0.0f, -3.0f) - rest);   // (pointing at the dot)
        handM = headM * glm::translate(mat4(1.0f), rest) * glm::toMat4(glm::quat_cast(glm::inverse(glm::lookAt(vec3(0.0f), aim, vec3(0, 1, 0)))));
    }
    static float holdDistance = 0.6f;
    if (m.grabStarted) holdDistance = hitSomething ? std::max(0.3f, hit.distance) : 0.6f;
    vec3 grabPoint = m.grabbing ? m.rayOrigin + m.rayDir * holdDistance : m.tip;
    quat grabRot = glm::quat_cast(glm::inverse(glm::lookAt(vec3(0.0f), m.rayDir, vec3(0, 1, 0))));
    if (inHand) {                                                  // held in the hand: in front of the palm, turning with it
        grabPoint = vec3(handM * vec4(-0.06f, -0.01f, 0.0f, 1.0f));
        grabRot = glm::quat_cast(mat3(handM));
    }
    m.velocity = dt > 0.0f ? (grabPoint - m.grabPoint) / dt : vec3(0.0f);
    m.grabPoint = grabPoint;
    m.grabRot = grabRot;
    VR::Interactors()[VR::LeftHand].active = VR::Interactors()[VR::RightHand].active = false;
    if (!firstPerson) {
        vec3 toTarget = m.grabPoint - shoulder;
        float dist = glm::length(toTarget);
        vec3 dir = dist > 1e-4f ? toTarget / dist : m.rayDir;
        const float armLength = 0.5f;
        vec3 handPos = shoulder + dir * std::min(dist, armLength) - dir * 0.05f;
        handM = glm::translate(mat4(1.0f), handPos) * glm::toMat4(glm::quat_cast(glm::inverse(glm::lookAt(vec3(0.0f), dir, vec3(0, 1, 0)))));
    }
    VRBody* body = FindBody(rig);
    if (body) body->FitEyeHeight(eyeHeight);                       // (once: it stands at your eye height)
    if (VRHand* h = Hand(1)) {
        h->SetMode(VRHand::Mode::Mouse);
        h->GetBrick()->SetWorldMatrix(handM);
        h->SetCurl(m.grab, m.grab);
        h->SetArm(body ? 0.0f : glm::distance(vec3(handM[3]), shoulder) + 0.35f);   // (on past the shoulder: out of view)
    }
    if (VRHand* h = Hand(0)) h->SetMode(VRHand::Mode::Hidden);
    if (body) {                                                    // the body's right arm holds the hand (at its wrist); the left one hangs
        mat4 wrist = handM * glm::translate(mat4(1.0f), WristOffset(1));
        body->Pose(headM, nullptr, &wrist, dt);
    }

    // first person: a dot in the middle of the view (where the hand reaches)
    Brick* crosshair = Spawned(m_crosshairId);
    if (firstPerson && !crosshair) {
        crosshair = Bricks::SpawnShape(Bricks::Sphere, vec3(0.0f), vec4(1.0f), false);
        if (crosshair) {
            crosshair->name = "Crosshair";
            crosshair->SetParent(head, false);
            crosshair->transform.position = vec3(0.0f, 0.0f, -0.3f);
            crosshair->transform.scale = vec3(0.004f);
            if (auto* mr = crosshair->GetComponent<MeshRenderer>()) mr->castShadows = false;
            m_crosshairId = crosshair->id;
        }
    }
    if (crosshair) crosshair->active = firstPerson;
}

// ---- headset: sticks ----
void VRRig::HeadsetLocomotion(float dt)
{
    if (!m_xr) return;
    Brick* rig = GetBrick();
    Brick* head = Head();
    const Session::HandInput& L = m_xr->hands[0];
    const Session::HandInput& R = m_xr->hands[1];
    // left stick: walk where you look
    if (head && glm::length(L.stick) > 0.15f) {
        vec3 f = vec3(head->WorldMatrix() * vec4(0, 0, -1, 0));
        f.y = 0.0f;
        if (glm::length(f) > 1e-4f) {
            f = glm::normalize(f);
            vec3 r = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
            MoveRig(rig, (f * L.stick.y + r * L.stick.x) * moveSpeed * dt);
        }
    }
    TryJump(L.primary || R.primary);                        // A / X
    // right stick: teleport (forward), turn (sideways)
    VR::Interactor& aimHand = VR::Interactors()[VR::RightHand];
    bool wantAim = teleport && R.stick.y > 0.6f && std::fabs(R.stick.x) < 0.5f;
    if (wantAim) {
        m_aiming = true;
        RaycastHit hit;
        vec3 dir = glm::normalize(aimHand.rayDir - vec3(0.0f, 0.25f, 0.0f));   // a little downwards: easier to hit the floor
        m_teleportValid = Physics::Raycast(aimHand.rayOrigin, dir, teleportRange, hit, false, Physics::Default) &&
                          hit.point.y < (head ? head->WorldPosition().y : 2.0f);
        m_teleportPoint = hit.point;
        UpdateMarker(m_teleportValid, m_teleportPoint);
    } else if (m_aiming) {
        m_aiming = false;
        UpdateMarker(false, vec3(0.0f));
        if (m_teleportValid && head) {
            vec3 headPos = head->WorldPosition(), rigPos = rig->WorldPosition();
            vec3 offset(headPos.x - rigPos.x, 0.0f, headPos.z - rigPos.z);
            vec3 to = vec3(m_teleportPoint.x, m_teleportPoint.y, m_teleportPoint.z) - offset;
            if (CharacterController* cc = rig->GetComponent<CharacterController>(); cc && cc->enabled) cc->Teleport(to);   // (and out of any wall)
            else rig->SetWorldPosition(to);
            VR::Haptic(VR::RightHand, 0.3f, 0.05f);
        }
    }
    if (!m_aiming) {
        if (turnMode == 0) {
            if (std::fabs(R.stick.x) > 0.7f && !m_turned) { TurnAroundHead(R.stick.x > 0 ? -snapAngle : snapAngle); m_turned = true; }
            if (std::fabs(R.stick.x) < 0.3f) m_turned = false;
        } else if (std::fabs(R.stick.x) > 0.2f) TurnAroundHead(-R.stick.x * turnSpeed * dt);
    }
}

// ---- headset: one frame (after the scene updated) ----
void VRRig::RenderFrame(const Scene& scene, double time, bool playing)
{
    if (!playing || !m_xr || !m_started) return;
    Session& s = *m_xr;
    if (!s.PollEvents()) {
        Log::Info("VR: the headset session ended");
        SceneRenderer::SetMirror(0, 0, 0);
        s.Stop();
        m_xr.reset();
        VR::g_headset = false;
        VR::g_haptic = nullptr;
        RestoreVSync();                                 // the desktop screen sets the pace again
        return;
    }
    if (!s.running) return;
    static double lastTime = 0.0;
    float frameDt = lastTime > 0.0 && time > lastTime ? (float)std::min(0.1, time - lastTime) : 1.0f / 72.0f;
    lastTime = time;
    auto dt = [frameDt]() { return frameDt; };

    XrFrameWaitInfo wi { XR_TYPE_FRAME_WAIT_INFO };
    XrFrameState fs { XR_TYPE_FRAME_STATE };
    Watchdog::Step("VR: waiting for the headset's next frame (xrWaitFrame)");
    if (XR_FAILED(s.xrWaitFrame(s.session, &wi, &fs))) return;
    XrFrameBeginInfo bi { XR_TYPE_FRAME_BEGIN_INFO };
    Watchdog::Step("VR: starting the frame (xrBeginFrame)");
    if (XR_FAILED(s.xrBeginFrame(s.session, &bi))) return;
    Watchdog::Step("VR: head, hands and body");

    // where everything is
    s.ReadInput();
    Brick* rigBrick = GetBrick();
    mat4 rig = Unscaled(rigBrick->WorldMatrix());
    XrViewLocateInfo vl { XR_TYPE_VIEW_LOCATE_INFO };
    vl.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    vl.displayTime = fs.predictedDisplayTime;
    vl.space = s.space;
    XrViewState vs { XR_TYPE_VIEW_STATE };
    XrView views[2] { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
    uint32_t viewCount = 0;
    bool haveViews = XR_SUCCEEDED(s.xrLocateViews(s.session, &vl, &vs, 2, &viewCount, views)) && viewCount == 2 &&
                     (vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) && (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT);

    XrSpaceLocation headLoc { XR_TYPE_SPACE_LOCATION };
    if (XR_SUCCEEDED(s.xrLocateSpace(s.viewSpace, s.space, fs.predictedDisplayTime, &headLoc)) &&
        (headLoc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        if (!s.stage && !s.floorSet) { s.floorOffset = eyeHeight - headLoc.pose.position.y; s.floorSet = true; }   // LOCAL: no floor known
    }
    mat4 lift = glm::translate(mat4(1.0f), vec3(0.0f, s.stage ? 0.0f : s.floorOffset, 0.0f));
    if (Brick* head = Head(); head && (headLoc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) SetLocal(head, lift * PoseMatrix(headLoc.pose));

    // hands: controllers or hand tracking
    mat4 wrist[2] { mat4(1.0f), mat4(1.0f) };   // where the body's arms end
    bool haveWrist[2] { false, false };
    for (int h = 0; h < 2; ++h) {
        Session::HandInput& in = s.hands[h];
        XrSpaceLocation gl { XR_TYPE_SPACE_LOCATION }, al { XR_TYPE_SPACE_LOCATION };
        bool gripOk = XR_SUCCEEDED(s.xrLocateSpace(s.gripSpace[h], s.space, fs.predictedDisplayTime, &gl)) &&
                      (gl.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) && (gl.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
        bool aimOk = XR_SUCCEEDED(s.xrLocateSpace(s.aimSpace[h], s.space, fs.predictedDisplayTime, &al)) &&
                     (al.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
        if (gripOk) in.grip = lift * PoseMatrix(gl.pose);
        if (aimOk) in.aim = lift * PoseMatrix(al.pose); else if (gripOk) in.aim = in.grip;
        in.pose = gripOk;
        in.tracked = false;
        if (s.tracker[h]) {
            XrHandJointsLocateInfoEXT li { XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT };
            li.baseSpace = s.space;
            li.time = fs.predictedDisplayTime;
            XrHandJointLocationsEXT locs { XR_TYPE_HAND_JOINT_LOCATIONS_EXT };
            locs.jointCount = XR_HAND_JOINT_COUNT_EXT;
            locs.jointLocations = in.joints;
            in.tracked = XR_SUCCEEDED(s.xrLocateHandJointsEXT(s.tracker[h], &li, &locs)) && locs.isActive;
        }
        VR::Interactor& it = VR::Interactors()[(size_t)h];
        bool was = it.grabbing;
        VRHand* hand = Hand(h);
        haveWrist[h] = false;
        if (in.tracked) {                                        // hand tracking: pinch to grab, index tip to poke
            auto P = [&](int j) { const XrVector3f& p = in.joints[j].pose.position; return vec3(rig * lift * vec4(p.x, p.y, p.z, 1.0f)); };
            vec3 thumb = P(XR_HAND_JOINT_THUMB_TIP_EXT), index = P(XR_HAND_JOINT_INDEX_TIP_EXT), palm = P(XR_HAND_JOINT_PALM_EXT);
            float pinch = std::clamp(1.0f - (glm::distance(thumb, index) - 0.015f) / 0.03f, 0.0f, 1.0f);
            it.active = true;
            it.ray = false;
            it.tip = index;
            vec3 gp = (thumb + index) * 0.5f * pinch + palm * (1.0f - pinch);
            it.velocity = dt() > 0 ? (gp - it.grabPoint) / dt() : vec3(0.0f);
            it.grabPoint = gp;
            it.grabRot = glm::quat_cast(mat3(rig * lift * PoseMatrix(in.joints[XR_HAND_JOINT_PALM_EXT].pose)));
            it.grab = pinch;
            vec3 world[XR_HAND_JOINT_COUNT_EXT];
            float radius[XR_HAND_JOINT_COUNT_EXT];
            for (int j = 0; j < XR_HAND_JOINT_COUNT_EXT; ++j) { world[j] = P(j); radius[j] = in.joints[j].radius; }
            if (hand) { hand->SetMode(VRHand::Mode::HandTracking); hand->SetJoints(world, radius, XR_HAND_JOINT_COUNT_EXT); }
            wrist[h] = rig * lift * PoseMatrix(in.joints[XR_HAND_JOINT_WRIST_EXT].pose);   // (its -Z points to the fingers)
            haveWrist[h] = true;
        } else if (in.pose) {                                    // a controller
            mat4 world = rig * in.grip;
            it.active = true;
            it.ray = false;
            it.tip = vec3(world * vec4(0.0f, -0.02f, -0.09f, 1.0f));   // about where the index finger is
            vec3 gp = vec3(world * vec4(0.0f, 0.0f, -0.03f, 1.0f));
            it.velocity = dt() > 0 ? (gp - it.grabPoint) / dt() : vec3(0.0f);
            it.grabPoint = gp;
            it.grabRot = glm::quat_cast(mat3(world));
            it.grab = in.grab;
            if (hand) {
                hand->SetMode(in.controller ? VRHand::Mode::Controller : VRHand::Mode::Hand);
                SetLocal(hand->GetBrick(), in.grip);
                hand->SetCurl(in.grab, in.trigger);
            }
            wrist[h] = world * glm::translate(mat4(1.0f), WristOffset(h));   // the heel of the hand
            haveWrist[h] = true;
        } else {
            it.active = false;
            it.grab = 0.0f;
            if (hand) hand->SetMode(VRHand::Mode::Hidden);
        }
        mat4 aimWorld = rig * in.aim;
        it.rayOrigin = vec3(aimWorld[3]);
        it.rayDir = glm::normalize(vec3(aimWorld * vec4(0, 0, -1, 0)));
        it.grabbing = it.active && it.grab > (was ? 0.35f : 0.6f);  // a little hysteresis
        it.grabStarted = it.grabbing && !was;
        it.grabEnded = !it.grabbing && was;
    }
    VR::Interactors()[VR::Mouse].active = false;
    if (VRBody* body = FindBody(rigBrick); body && Head())            // your body follows your head, its arms end at your wrists
        body->Pose(Head()->WorldMatrix(), haveWrist[0] ? &wrist[0] : nullptr, haveWrist[1] ? &wrist[1] : nullptr, dt());

    // the eyes
    XrCompositionLayerProjectionView layerViews[2] {};
    bool rendered = false;
    Camera* cam = Head() ? Head()->GetComponent<Camera>() : nullptr;
    if (fs.shouldRender && haveViews) {
        SceneRenderer::BeginSharedShadows();                // (one shadow map for both eyes)
        for (int e = 0; e < 2; ++e) {
            Watchdog::Step("VR: drawing the eyes");
            Session::Eye& eye = s.eyes[e];
            mat4 eyeWorld = rig * lift * PoseMatrix(views[e].pose);
            float n = cam ? std::max(0.01f, cam->nearClip) : 0.05f, f = cam ? cam->farClip : 1000.0f;
            const XrFovf& fov = views[e].fov;
            mat4 proj = glm::frustum(std::tan(fov.angleLeft) * n, std::tan(fov.angleRight) * n,
                                     std::tan(fov.angleDown) * n, std::tan(fov.angleUp) * n, n, f);
            CameraView cv = cam ? cam->GetCameraView((float)eye.width / (float)eye.height) : CameraView();
            RenderView rv;
            rv.view = glm::inverse(eyeWorld);
            rv.projection = proj;
            rv.cameraPosition = vec3(eyeWorld[3]);
            rv.clearColor = cv.clearColor;
            rv.drawSky = cv.drawSky;
            rv.time = (float)scene.Time();
            eye.fb.Resize(eye.width, eye.height);
            eye.fb.Bind();
            rv.target = &eye.fb;
            SceneRenderer::Render(scene, rv);

            uint32_t index = 0;
            XrSwapchainImageAcquireInfo ai { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
            Watchdog::Step("VR: waiting for the headset's picture (xrAcquire/WaitSwapchainImage)");
            if (XR_FAILED(s.xrAcquireSwapchainImage(eye.swapchain, &ai, &index))) continue;
            XrSwapchainImageWaitInfo wsi { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
            wsi.timeout = XR_INFINITE_DURATION;
            s.xrWaitSwapchainImage(eye.swapchain, &wsi);
            Watchdog::Step("VR: copying the eye to the headset");
            XR::CopyToSwapchainImage(eye.fb.ColorTexture(), eye.width, eye.height, XR::SwapchainImageHandle(eye.images.data(), index), s.format);
            XrSwapchainImageReleaseInfo ri { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
            s.xrReleaseSwapchainImage(eye.swapchain, &ri);

            layerViews[e] = { XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
            layerViews[e].pose = views[e].pose;
            layerViews[e].fov = views[e].fov;
            layerViews[e].subImage.swapchain = eye.swapchain;
            layerViews[e].subImage.imageRect = { { 0, 0 }, { eye.width, eye.height } };
            rendered = true;
        }
        SceneRenderer::EndSharedShadows();
        // the desktop window shows the left eye (instead of drawing the scene a third time)
        if (rendered) SceneRenderer::SetMirror(s.eyes[0].fb.ColorTexture(), s.eyes[0].width, s.eyes[0].height);
    }
    XrCompositionLayerProjection layer { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
    layer.space = s.space;
    layer.viewCount = 2;
    layer.views = layerViews;
    // (the projection views keep the runtime's own poses: the LOCAL-space lift only moves where our world is drawn from)
    const XrCompositionLayerBaseHeader* layers[] = { (const XrCompositionLayerBaseHeader*)&layer };
    XrFrameEndInfo ei { XR_TYPE_FRAME_END_INFO };
    ei.displayTime = fs.predictedDisplayTime;
    ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    ei.layerCount = rendered ? 1 : 0;
    ei.layers = rendered ? layers : nullptr;
    Watchdog::Step("VR: handing the frame to the headset (xrEndFrame)");
    s.xrEndFrame(s.session, &ei);
    Watchdog::Step("the frame: after the headset frame");
    (void)time;
}

REGISTER_COMPONENT(VRRig, "VR/VR Rig")

// =============================================================================
//  VR Hand
// =============================================================================
void VRHand::Reflect(Reflector& r)
{
    r.Enum("Side", side, { "Left", "Right" });
    r.Field("Color", color);
    r.Field("Show Controller", showController, Tooltip("While you hold a controller it shows inside the hand"));
}

namespace {
    Brick* Part(Bricks::Shape shape, Brick* parent, const char* name, const vec3& pos, const vec3& scale, const vec4& color, const vec3& rot = vec3(0.0f))
    {
        Brick* b = Bricks::SpawnShape(shape, vec3(0.0f), color, false);
        if (!b) return nullptr;
        b->name = name;
        b->SetParent(parent, false);
        b->transform.position = pos;
        b->transform.rotation = rot;
        b->transform.scale = scale;
        if (auto* mr = b->GetComponent<MeshRenderer>()) mr->castShadows = false;
        return b;
    }
}

void VRHand::Start() { Build(); SetMode(Mode::Hidden); }

void VRHand::Build()
{
    Brick* me = GetBrick();
    float s = side == 0 ? -1.0f : 1.0f;              // mirror the left hand
    // the hand: palm + four fingers + thumb, each finger on a knuckle that bends
    m_model = Bricks::Spawn("Hand Model", me->WorldPosition(), me);
    m_model->SetParent(me, false);
    m_model->transform.position = vec3(0.0f);
    Part(Bricks::Cube, m_model, "Palm", vec3(-0.01f * s, 0.0f, 0.03f), vec3(0.025f, 0.085f, 0.095f), color);
    const float x[4] = { -0.028f, -0.009f, 0.009f, 0.026f };
    const float len[4] = { 0.075f, 0.082f, 0.077f, 0.062f };
    m_fingers.clear();
    for (int f = 0; f < 4; ++f) {
        Brick* knuckle = Bricks::Spawn("Finger", vec3(0.0f), m_model);
        knuckle->SetParent(m_model, false);
        knuckle->transform.position = vec3(-0.01f * s, -x[f], -0.017f);
        Part(Bricks::Cube, knuckle, "Bone", vec3(0.0f, 0.0f, -len[f] * 0.5f), vec3(0.02f, 0.017f, len[f]), color);
        m_fingers.push_back(knuckle);
    }
    Brick* thumb = Bricks::Spawn("Thumb", vec3(0.0f), m_model);
    thumb->SetParent(m_model, false);
    thumb->transform.position = vec3(0.005f * s, 0.045f, 0.03f);
    thumb->transform.rotation = vec3(0.0f, 25.0f * s, 35.0f * s);
    Part(Bricks::Cube, thumb, "Bone", vec3(0.0f, 0.0f, -0.03f), vec3(0.02f, 0.02f, 0.06f), color);
    m_fingers.push_back(thumb);

    // the forearm (desktop): from the wrist back along +Z - a wrist joint, then the arm, stretched to the shoulder
    m_arm = Bricks::Spawn("Arm Model", vec3(0.0f), me);
    m_arm->SetParent(me, false);
    m_arm->transform.position = vec3(-0.01f * s, 0.0f, 0.075f);
    Part(Bricks::Cube, m_arm, "Wrist", vec3(0.0f, 0.0f, 0.02f), vec3(0.03f, 0.055f, 0.04f), color);
    m_forearm = Bricks::Spawn("Forearm Length", vec3(0.0f), m_arm);
    m_forearm->SetParent(m_arm, false);
    m_forearm->transform.position = vec3(0.0f, 0.0f, 0.04f);
    Part(Bricks::Cube, m_forearm, "Forearm", vec3(0.0f, 0.0f, 0.5f), vec3(0.045f, 0.065f, 1.0f), color * vec4(0.85f, 0.85f, 0.85f, 1.0f));
    m_arm->active = false;

    // the controller, held in the hand
    m_controller = Bricks::Spawn("Controller Model", vec3(0.0f), me);
    m_controller->SetParent(me, false);
    m_controller->transform.position = vec3(0.0f);
    vec4 dark(0.09f, 0.09f, 0.1f, 1.0f), mid(0.18f, 0.18f, 0.2f, 1.0f);
    Part(Bricks::Cylinder, m_controller, "Handle", vec3(0.0f, -0.01f, 0.02f), vec3(0.034f, 0.11f, 0.034f), dark, vec3(-70.0f, 0.0f, 0.0f));
    Part(Bricks::Cylinder, m_controller, "Ring", vec3(0.0f, 0.03f, -0.04f), vec3(0.085f, 0.012f, 0.085f), mid, vec3(-20.0f, 0.0f, 0.0f));
    Part(Bricks::Cylinder, m_controller, "Face", vec3(0.0f, 0.02f, -0.01f), vec3(0.05f, 0.02f, 0.05f), dark, vec3(-70.0f, 0.0f, 0.0f));
    Part(Bricks::Sphere, m_controller, "Stick", vec3(0.0f, 0.035f, -0.005f), vec3(0.016f), mid);

    // hand tracking: a ball per joint
    m_joints = Bricks::Spawn("Joints", vec3(0.0f), me);
    m_joints->SetParent(me, false);
    m_jointBricks.clear();
    for (int j = 0; j < 26; ++j) m_jointBricks.push_back(Part(Bricks::Sphere, m_joints, "Joint", vec3(0.0f), vec3(0.016f), color));
}

void VRHand::SetArm(float length)
{
    if (!m_arm) return;
    m_arm->active = length > 0.01f && m_mode == Mode::Mouse;
    if (m_arm->active && m_forearm) m_forearm->transform.scale = vec3(1.0f, 1.0f, std::max(length - 0.115f, 0.01f));
}

void VRHand::SetMode(Mode m)
{
    if (!m_model) return;
    m_mode = m;
    if (m_arm && m != Mode::Mouse) m_arm->active = false;
    m_model->active = m == Mode::Controller || m == Mode::Mouse || m == Mode::Hand;
    m_controller->active = m == Mode::Controller && showController;
    m_joints->active = m == Mode::HandTracking;
}

void VRHand::SetCurl(float grip, float trigger)
{
    float curl = std::clamp(grip, 0.0f, 1.0f), index = std::max(curl * 0.6f, std::clamp(trigger, 0.0f, 1.0f));
    float key = curl + index * 2.0f;
    if (std::fabs(key - m_curl) < 0.01f) return;
    m_curl = key;
    float s = side == 0 ? -1.0f : 1.0f;              // fingers close towards the palm (-X right hand, +X left)
    for (size_t f = 0; f < m_fingers.size(); ++f) {
        if (f + 1 == m_fingers.size()) { m_fingers[f]->transform.rotation = vec3(0.0f, (25.0f + 30.0f * curl) * s, 35.0f * s); continue; }   // thumb
        float c = f == 0 ? index : curl;                                                                        // index finger: the trigger
        m_fingers[f]->transform.rotation = vec3(0.0f, 85.0f * c * s, 0.0f);
    }
}

void VRHand::SetJoints(const vec3* world, const float* radii, int count)
{
    for (int j = 0; j < count && j < (int)m_jointBricks.size(); ++j) {
        Brick* b = m_jointBricks[(size_t)j];
        if (!b) continue;
        b->SetWorldPosition(world[j]);
        float d = std::clamp(radii[j] * 2.0f, 0.008f, 0.04f);
        b->transform.scale = vec3(d);
    }
}

REGISTER_COMPONENT(VRHand, "VR/VR Hand")

} // namespace BE
