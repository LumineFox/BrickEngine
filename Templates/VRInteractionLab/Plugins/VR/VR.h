// =============================================================================
//  VR.h  -  the VR plugin: a VR Rig, blue hands and things to touch.
//
//  Components (Add Component > VR):
//    VR Rig              the player. Children: a Head (Camera) and two hands (VR Hand). With a headset (start the
//                        game or the editor with --VR; Quest games always) it shows each eye in the headset and
//                        follows your head and hands. Without one: desktop mode - WASD to walk, hold the right
//                        mouse button to look around, the left mouse button is your hand.
//    VR Hand             a blue hand. Holding a controller: the controller shows inside the hand. Hand tracking:
//                        just the hand (the controller comes back when you pick it up again).
//    Interactive Button  press it with a finger (or click it). Momentary or Toggle.
//    Slider              a knob that slides along a track; grab it and move it. Notches optional.
//    Grabbable           pick it up (grip / pinch, or hold the left mouse button), throw it.
//    Snapper             goes with a Grabbable: snaps into a Snap Receiver with the same Tag when let go near it.
//    Snap Receiver       a slot: shows where the Snapper will go while you hold one near it.
//
//  Lua scripts on the same brick get events (define the functions you want):
//    Interactive Button: OnPressed(), OnReleased(), OnToggled(on)
//    Slider:             OnValueChanged(value), OnNotch(index)
//    Grabbable:          OnGrabbed(hand), OnDropped(hand)            hand: 1 left, 2 right, 3 mouse
//    Snapper:            OnSnapped(receiverBrick), OnUnsnapped(receiverBrick)
//    Snap Receiver:      OnSnapped(snapperBrick), OnUnsnapped(snapperBrick)
//  and can read any value with Comps.GetField(b, "Slider", "Value"), Comps.GetField(b, "InteractiveButton", "On") ...
//
//  The headset part (OpenXR) goes through the engine's door, Engine/XR/XR.h: the engine finds the headset before
//  the GPU starts and copies the pictures into the headset; this plugin does the rest.
// =============================================================================
#pragma once
#include "Engine.h"
#include "Rendering/RenderHooks.h"
#include "Brickgamelibs/Components.h"
#include <vector>
#include <string>

namespace BE {
namespace VR {

enum InteractorId { LeftHand = 0, RightHand = 1, Mouse = 2 };

// A hand (or, in desktop mode, the mouse) as the things you can touch see it this frame
struct Interactor {
    int   id = LeftHand;
    bool  active = false;
    bool  ray = false;               // desktop: points with a ray from the camera instead of touching
    vec3  rayOrigin { 0.0f }, rayDir { 0.0f, 0.0f, -1.0f };
    vec3  tip { 0.0f };              // the poke point: index fingertip (desktop: where the ray is)
    vec3  grabPoint { 0.0f };        // where held things are held (the palm; desktop: out along the ray)
    quat  grabRot { 1, 0, 0, 0 };
    vec3  velocity { 0.0f };         // m/s, for throwing
    float grab = 0.0f;               // 0..1 grip (controller), pinch (hand tracking), left button (mouse)
    bool  grabbing = false, grabStarted = false, grabEnded = false;
    Brick* held = nullptr;           // what it holds right now (one thing at a time)
    Brick* hover = nullptr;          // desktop: what the mouse ray points at (within reach)
    bool  holdInHand = false;        // (desktop first person) a picked-up thing goes into the hand, not where it was hit
};

std::vector<Interactor>& Interactors();     // filled by the VR Rig every frame
Interactor* GetInteractor(int id);
// A short buzz on a hand's controller (amplitude 0..1). Does nothing for the mouse or without a headset.
void Haptic(int interactor, float amplitude, float seconds);
bool InHeadset();                           // a headset session is showing the game
bool DesktopMode();                         // no headset: mouse + keyboard

// Calls fn(args) on the Lua scripts of a brick that define it
void CallScripts(Brick* b, const char* fn, const std::vector<BE::FieldValue>& args);

// Is `b` the brick or one of its children (what a ray hit)?
bool IsPartOf(const Brick* hit, const Brick* b);

} // namespace VR
} // namespace BE
