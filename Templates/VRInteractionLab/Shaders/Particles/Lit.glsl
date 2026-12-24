// Particles/Lit.glsl - particles lit by the sun, point / spot lights and the ambient light,
// and shaded by the sun's shadows. Best for smoke, dust, clouds and debris (Blend Mode Transparent).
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
uniform float     u_Wrap = 0.6;            // 0 = hard light like a solid, 1 = light wraps all the way round (soft smoke)
uniform float     u_ReceiveShadows = 1.0;  // 1 = darker inside the sun's shadow
uniform vec4      u_Emission = vec4(0.0, 0.0, 0.0, 1.0);   // glow added on top (e.g. embers in smoke)
uniform float     u_AlphaCutoff = 0.5;
void main()
{
    vec4 c = texture(u_ParticleTexture, vUV) * vColor * u_Tint;
    vec3 albedo = pow(max(c.rgb, vec3(0.0)), vec3(2.2));
    vec3 N = normalize(be_CameraPos - vWorldPos);                        // a billboard faces the camera
    vec3 L = normalize(-be_LightDir);
    float wrap = clamp(u_Wrap, 0.0, 1.0);
    float diffuse = max((dot(N, L) + wrap) / (1.0 + wrap), 0.0);
    float shadow = u_ReceiveShadows > 0.5 ? BE_Shadow(vWorldPos, L, L) : 1.0;
    vec3 light = be_LightColor * diffuse * shadow + BE_AmbientLight(vec3(0.0, 1.0, 0.0)) * 0.5 + BE_AmbientLight(N) * 0.5;
    for (int i = 0; i < be_PointLightCount; ++i) {
        vec3 Lp;
        vec3 lc = BE_PointLight(i, vWorldPos, Lp);
        light += lc * max((dot(N, Lp) + wrap) / (1.0 + wrap), 0.0);
    }
    vec3 color = albedo * light + u_Emission.rgb * u_Emission.a;
    FragColor = BE_ParticleFinish(BE_ToneMap(color), c.a, vWorldPos, u_AlphaCutoff);
}
