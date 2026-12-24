// =============================================================================
//  FrameBlock.h  -  the per-frame data every material shader shares.
//
//  Camera, sun, ambient, fog, shadows and point / spot lights are put in ONE
//  buffer once per view (uniform block "BrickFrame", binding point 0) instead of
//  being sent again for every object - much less work for the CPU and driver.
//  It's the same layout Vulkan uses (a uniform buffer), so shaders stay portable.
//
//  GLSL side: Shaders/Include/BrickFrame.glsl (std140). Keep both in sync - the
//  engine checks the offsets when the first shader using it loads.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <cstddef>

namespace BE {

struct FrameBlock {                      // std140 layout, 960 bytes
    mat4  view;                          //   0
    mat4  projection;                    //  64
    mat4  lightViewProj;                 // 128
    vec3  cameraPos;     float time;     // 192
    vec3  lightDir;      int   fogMode;  // 208
    vec3  lightColor;    float fogStart; // 224
    vec3  ambient;       float fogEnd;   // 240
    vec3  ambientSky;    float fogDensity;      // 256
    vec3  ambientGround; int   pointCount;      // 272
    vec3  fogColor;      int   shadowsOn;       // 288
    float shadowStrength, shadowSoftness, pad0, pad1;   // 304
    vec4  pointPos[8];                   // 320  (xyz)
    vec4  pointColor[8];                 // 448  (xyz)
    vec4  pointRange[8];                 // 576  (x)
    vec4  pointDir[8];                   // 704  (xyz)
    vec4  pointCone[8];                  // 832  (xy)
};
static_assert(sizeof(FrameBlock) == 960, "FrameBlock must match Include/BrickFrame.glsl (std140)");

// Checks the GLSL block against this struct (once); logs an error if they differ
void VerifyFrameBlockLayout(unsigned int program);

} // namespace BE
