// =============================================================================
//  Engine.h  -  Include this one header in your scripts.
//
//      #include "Engine.h"
//      using namespace BE;
// =============================================================================
#pragma once

// Core
#include "Core/Math.h"
#include "Core/Log.h"
#include "Core/Input.h"
#include "Core/Reflect.h"

// Scene
#include "Scene/Component.h"
#include "Scene/Brick.h"
#include "Scene/Scene.h"

// Plugins (built-in components)
#include "Rendering/Material.h"
#include "Rendering/SceneSettings.h"
#include "Rendering/MeshRenderer.h"
#include "Rendering/Camera.h"
#include "Rendering/Light.h"
#include "Physics/DynamicBone.h"
#include "Physics/Colliders.h"
#include "Skinning/Skinmesh.h"
#include "Skinning/SkinSkeleton.h"
#include "Media/AnimatedTexture.h"
#include "Media/Sound.h"
#include "Animation/Animator.h"
#include "Effects/ParticleSystem.h"

// Brickgamelibs plugin: Bricks::, Timers::, Mathf::, Random::, Physics:: helpers
#include "Brickgamelibs/Brickgamelibs.h"

// Window Popup (a second scene in its own desktop window) - after Brickgamelibs, it uses it
#include "Windows/WindowPopup.h"
