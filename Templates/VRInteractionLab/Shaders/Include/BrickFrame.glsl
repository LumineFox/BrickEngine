// =============================================================================
//  BrickFrame.glsl  -  the engine's per-frame data, in one uniform block.
//  Filled once per view (not per object), which is faster - and it's how Vulkan
//  wants it too. BrickVertex.glsl and BrickLighting.glsl include it for you.
//  (Must match Engine/Graphics/FrameBlock.h.)
// =============================================================================
#ifndef BRICK_FRAME_GLSL
#define BRICK_FRAME_GLSL
layout(std140) uniform BrickFrame {
    mat4  be_View;
    mat4  be_Projection;
    mat4  be_LightViewProj;
    vec3  be_CameraPos;      float be_Time;
    vec3  be_LightDir;       int   be_FogMode;          // sun direction (towards the ground); fog 0 off, 1 linear, 2 exponential
    vec3  be_LightColor;     float be_FogStart;         // sun color * intensity
    vec3  be_Ambient;        float be_FogEnd;           // horizon ambient
    vec3  be_AmbientSky;     float be_FogDensity;
    vec3  be_AmbientGround;  int   be_PointLightCount;  // point + spot lights
    vec3  be_FogColor;       int   be_ShadowsOn;
    float be_ShadowStrength; float be_ShadowSoftness;   float be_FramePad0; float be_FramePad1;
    vec3  be_PointLightPos[8];
    vec3  be_PointLightColor[8];
    float be_PointLightRange[8];
    vec3  be_PointLightDir[8];     // spot lights: the way the cone points
    vec2  be_PointLightCone[8];    // spot lights: cos(outer), cos(inner) half-angles. Point lights: (-2, -1)
};
#endif
