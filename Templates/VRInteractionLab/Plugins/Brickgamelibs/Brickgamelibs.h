// =============================================================================
//  Brickgamelibs  (Plugin)  -  helpers that make scripts shorter.
//
//  Every script already has these through  #include "Engine.h".
//  Every function takes the brick it works on.
//
//    Transforms     position / rotation / scale / parenting / directions / space conversion
//    BrickObjects   active, name, id, empty?
//    Comps          any component: Get / Add / Remove / SetEnabled / SetHidden (by type or name)
//                   + ANY Inspector field of ANY component by name: GetField / SetField / Field<T>
//                     (built-in components, your C++ scripts, Lua script props, lists, shader values)
//    Scripts        Lua scripts from C++: Get / Set their variables, Call their functions
//    UI             UI layers: Find("HUD/Score"), SetText, ShowLayer, OnClick, OnValueChanged, GetField ...
//    Popups         Window Popups (a second scene in its own window): Open / Close, FindIn, FindInMain
//    GameData       values shared by every scene (main + popup windows), C++ and Lua: Set / Get / SaveToFile
//    GPU            which graphics API and card the game runs on: API(), Version(), Name(), Summary()
//    Materials      shader, colors, values, textures (images or .stex), blend mode, layer
//    MeshRenderers  shape, model, visible, shadows (+ material shortcuts)
//    Cameras        main camera, FOV, ortho, clip planes, screen <-> world
//    Lights         type, color, intensity, range, shadows
//    Bodies         Dynamic Bone: velocity, force, impulse, mass, gravity, kinematic
//    Colliders      trigger, bounciness, friction, size, radius, bounds, overlaps
//    Skins          Skinmesh + Skin Skeleton: foundation, bones by name/index, pose
//    Scenes         Scene Settings: sky, background, ambient, fog, bake
//    Bricks         find / spawn / clone / destroy bricks in the playing scene
//    Timers         run code later or repeatedly:  Timers::After(2.0f, [=]{ ... });
//    Mathf, Random  math and random helpers
//    Physics        Physics::Raycast(...), Physics::OverlapSphere(...)
//
//  It's normal C++ in your project's Plugins folder: read it, change it,
//  add your own helpers - it recompiles like any script.
// =============================================================================
#pragma once
#include "Brickgamelibs/Transforms.h"
#include "Brickgamelibs/Components.h"
#include "Brickgamelibs/Mathf.h"
#include "Brickgamelibs/Random.h"
#include "Brickgamelibs/Bricks.h"
#include "Brickgamelibs/Timers.h"
#include "Brickgamelibs/PhysicsQuery.h"
#include "Brickgamelibs/UI.h"
#include "Brickgamelibs/Windows.h"
#include "Brickgamelibs/GPU.h"
