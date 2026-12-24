// =============================================================================
//  BrickParticles.glsl  -  shared code for particle shaders (Shaders/Particles/).
//
//  The Particle System builds the quads and trails on the CPU, already in world
//  space, so a particle vertex shader only needs these inputs:
//      layout(location = 0) in vec3 aPosition;   world position
//      layout(location = 1) in vec4 aColor;      the particle's color (start color x color over lifetime ...)
//      layout(location = 2) in vec2 aUV;         texture coordinate (texture sheet frames already applied)
//      layout(location = 3) in vec2 aData;       x = age (0 born .. 1 dies), y = random 0..1 per particle
//
//  Fragment: #include "Include/BrickLighting.glsl" first, then this file, and finish with
//      FragColor = BE_ParticleFinish(rgb, alpha, worldPos, cutoff);
//  It handles every Blend Mode of the Particle Material (Transparent, Additive, Multiply,
//  Cutout) and fog (glowing Additive particles fade to nothing in fog instead of turning grey).
// =============================================================================
#ifndef BRICK_PARTICLES_GLSL
#define BRICK_PARTICLES_GLSL

float BE_FogAmount(vec3 worldPos)
{
    if (be_FogMode == 0) return 0.0;
    float dist = length(worldPos - be_CameraPos);
    return be_FogMode == 1 ? clamp((dist - be_FogStart) / (be_FogEnd - be_FogStart), 0.0, 1.0)
                           : 1.0 - exp(-pow(be_FogDensity * dist, 2.0));
}

vec4 BE_ParticleFinish(vec3 rgb, float alpha, vec3 worldPos, float cutoff)
{
    float fog = BE_FogAmount(worldPos);
    alpha = clamp(alpha, 0.0, 1.0);
    if (be_BlendMode == 3) return vec4(rgb * (1.0 - fog), alpha);                                   // additive
    if (be_BlendMode == 4) return vec4(mix(vec3(1.0), rgb, alpha * (1.0 - fog)), 1.0);              // multiply
    rgb = mix(rgb, pow(be_FogColor, vec3(1.0 / 2.2)), fog);
    if (be_BlendMode == 1) { if (alpha < cutoff) discard; return vec4(rgb, 1.0); }                  // cutout
    if (be_BlendMode == 0) return vec4(rgb, 1.0);                                                   // opaque
    return vec4(rgb, alpha);                                                                         // transparent
}
#endif
