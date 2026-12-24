// Particles/Unlit.glsl - the standard particle look: a texture tinted by each particle's color.
// Use it in a Particle Material (.pmat, Project > Create > Particle Material):
//   Blend Mode Additive    = glowing things (fire, sparks, magic, lasers)
//   Blend Mode Transparent = smoke, dust, leaves, rain
// Leave "Particle Texture" empty for a soft round dot.

#type vertex
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec2 aData;
#include "Include/BrickFrame.glsl"
out vec4 vColor;
out vec2 vUV;
out vec3 vWorldPos;
void main()
{
    vColor = aColor;
    vUV = aUV;
    vWorldPos = aPosition;
    gl_Position = be_Projection * be_View * vec4(aPosition, 1.0);
}

#type fragment
#version 330 core
#include "Include/BrickLighting.glsl"
#include "Include/BrickParticles.glsl"
in vec4 vColor;
in vec2 vUV;
in vec3 vWorldPos;
out vec4 FragColor;
uniform sampler2D u_ParticleTexture;
uniform vec4      u_Tint = vec4(1.0, 1.0, 1.0, 1.0);
uniform float     u_Brightness = 1.0;      // above 1 = stronger glow (Additive)
uniform float     u_AlphaCutoff = 0.5;     // Cutout only
void main()
{
    vec4 c = texture(u_ParticleTexture, vUV) * vColor * u_Tint;
    FragColor = BE_ParticleFinish(c.rgb * u_Brightness, c.a, vWorldPos, u_AlphaCutoff);
}
