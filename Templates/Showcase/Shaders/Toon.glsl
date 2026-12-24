// =============================================================================
//  Toon.glsl  -  cartoon / cel shading.
//    u_Bands          how many light steps (2 = hard light/shadow, 3-4 = softer)
//    u_ShadowColor    tint of the dark side and of cast shadows
//    u_RimAmount      bright edge where the surface turns away from you
//    u_SpecularSize   size of the crisp highlight (0 = none)
//  Receives the sun's shadows; works on Mesh Renderer and Skinmesh.
// =============================================================================

#type vertex
#version 330 core
#include "Include/BrickVertex.glsl"
out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
void main()
{
    mat4 M = BE_ModelMatrix();
    vec4 world = M * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    vNormal = mat3(transpose(inverse(M))) * aNormal;
    vUV = aUV;
    gl_Position = be_Projection * be_View * world;
}

#type fragment
#version 330 core
#include "Include/BrickLighting.glsl"
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;

uniform vec4      u_Color = vec4(0.95, 0.55, 0.35, 1.0);
uniform sampler2D u_AlbedoMap;
uniform vec2      u_Tiling = vec2(1.0, 1.0);
uniform float     u_Bands = 3.0;
uniform vec4      u_ShadowColor = vec4(0.42, 0.36, 0.58, 1.0);
uniform float     u_RimAmount = 0.35;
uniform float     u_RimPower = 3.0;
uniform float     u_SpecularSize = 0.12;
uniform vec4      u_SpecularColor = vec4(1.0, 1.0, 1.0, 1.0);
uniform float     u_Opacity = 1.0;
uniform float     u_AlphaCutoff = 0.5;

void main()
{
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(be_CameraPos - vWorldPos);
    vec3 L = normalize(-be_LightDir);
    vec4 tex = texture(u_AlbedoMap, vUV * u_Tiling);
    vec3 albedo = tex.rgb * u_Color.rgb;

    // stepped light: shadows from the sun count as "dark"
    float light = max(dot(N, L), 0.0) * BE_Shadow(vWorldPos, N, L);
    float bands = max(u_Bands, 2.0);
    float stepped = floor(light * bands) / (bands - 1.0);
    stepped = clamp(stepped, 0.0, 1.0);
    vec3 lit = albedo * max(be_LightColor, vec3(0.0));
    vec3 color = mix(albedo * u_ShadowColor.rgb, lit, stepped);
    color += albedo * BE_AmbientLight(N) * 0.5;

    // point lights: one hard step each
    for (int i = 0; i < be_PointLightCount; ++i) {
        vec3 Lp;
        vec3 c = BE_PointLight(i, vWorldPos, Lp);
        color += albedo * c * step(0.3, max(dot(N, Lp), 0.0));
    }

    // crisp highlight + rim light
    vec3 H = normalize(L + V);
    float spec = step(1.0 - u_SpecularSize * 0.25, max(dot(N, H), 0.0)) * step(0.01, u_SpecularSize) * stepped;
    color += u_SpecularColor.rgb * spec;
    float rim = pow(1.0 - max(dot(N, V), 0.0), u_RimPower);
    color += smoothstep(0.45, 0.55, rim) * u_RimAmount * max(dot(N, L), 0.15) * vec3(1.0);

    FragColor = BE_FinishAlpha(BE_ApplyFog(color, vWorldPos), tex.a * u_Color.a, u_AlphaCutoff, u_Opacity);
}
