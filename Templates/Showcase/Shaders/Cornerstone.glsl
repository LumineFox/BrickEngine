// =============================================================================
//  Cornerstone.glsl  -  the engine's standard, realistic shader (PBR).
//
//    Albedo        u_Color x u_AlbedoMap                (base color + texture)
//    Normal map    u_NormalMap, u_NormalStrength        (small bumps and dents)
//    Metal detail  u_Metallic, u_Smoothness x u_MetalSmoothMap  (R = metal, A = smoothness)
//    Height map    u_HeightMap, u_HeightScale           (parallax: bricks look deep)
//    Emission      u_EmissionColor x u_EmissionMap      (glow)
//    Transparency  u_Opacity  + the Material's Blend Mode / Transparency Layer
//                  u_AlphaCutoff for Cutout (leaves, fences)
//    Shadows       real-time from the sun (Light > Cast Shadows)
//    Ambient + fog from Scene Settings (sky gradient / baked from the skybox)
//    u_Tiling      repeat the textures (2,2 = twice in each direction)
//
//  Works on Mesh Renderer and Skinmesh (compiled with BE_SKINNED).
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

// ---- Material (shown in the Inspector) ----
uniform vec4      u_Color = vec4(1.0, 1.0, 1.0, 1.0);
uniform sampler2D u_AlbedoMap;
uniform sampler2D u_NormalMap;
uniform float     u_NormalStrength = 1.0;
uniform float     u_Metallic = 0.0;
uniform float     u_Smoothness = 0.5;
uniform sampler2D u_MetalSmoothMap;
uniform sampler2D u_HeightMap;
uniform float     u_HeightScale = 0.0;
uniform vec4      u_EmissionColor = vec4(0.0, 0.0, 0.0, 1.0);
uniform sampler2D u_EmissionMap;
uniform float     u_Opacity = 1.0;
uniform float     u_AlphaCutoff = 0.5;
uniform vec2      u_Tiling = vec2(1.0, 1.0);

const float PI = 3.14159265;

// Parallax occlusion mapping: march into the height map along the view ray
vec2 ParallaxUV(vec2 uv, vec3 viewTS)
{
    if (u_HeightScale <= 0.0) return uv;
    float layers = mix(32.0, 8.0, abs(viewTS.z));
    float layerDepth = 1.0 / layers;
    vec2 delta = viewTS.xy / max(viewTS.z, 0.1) * u_HeightScale / layers;
    float depth = 0.0;
    float mapDepth = 1.0 - texture(u_HeightMap, uv).r;     // white = high
    vec2 cur = uv;
    for (int i = 0; i < 32 && depth < mapDepth; ++i) {
        cur -= delta;
        mapDepth = 1.0 - texture(u_HeightMap, cur).r;
        depth += layerDepth;
    }
    // refine between the last two steps
    vec2 prev = cur + delta;
    float after = mapDepth - depth;
    float before = (1.0 - texture(u_HeightMap, prev).r) - depth + layerDepth;
    float w = after / (after - before);
    return mix(cur, prev, clamp(w, 0.0, 1.0));
}

float D_GGX(float NdotH, float a)
{
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float G_Smith(float NdotV, float NdotL, float roughness)
{
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    return (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
}
vec3 F_Schlick(float cosT, vec3 F0) { return F0 + (1.0 - F0) * pow(1.0 - cosT, 5.0); }

// Light from one direction (Cook-Torrance)
vec3 Shade(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness)
{
    vec3 H = normalize(V + L);
    float NdotL = max(dot(N, L), 0.0), NdotV = max(dot(N, V), 0.001), NdotH = max(dot(N, H), 0.0);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = F_Schlick(max(dot(H, V), 0.0), F0);
    float a = max(roughness * roughness, 0.002);
    vec3 spec = D_GGX(NdotH, a) * G_Smith(NdotV, NdotL, roughness) * F / (4.0 * NdotV * max(NdotL, 0.001));
    vec3 kd = (1.0 - F) * (1.0 - metallic);
    return (kd * albedo / PI + spec) * radiance * NdotL * PI;   // x PI: light intensity 1 = "fully lit"
}

void main()
{
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(be_CameraPos - vWorldPos);
    vec2 uv = vUV * u_Tiling;
    mat3 TBN = BE_TangentFrame(N, vWorldPos, uv);

    // height map -> shifted UVs
    vec3 viewTS = normalize(transpose(TBN) * V);
    uv = ParallaxUV(uv, viewTS);

    // albedo
    vec4 albedoTex = texture(u_AlbedoMap, uv);
    vec3 albedo = pow(albedoTex.rgb, vec3(2.2)) * u_Color.rgb;     // textures are sRGB
    float alpha = albedoTex.a * u_Color.a;

    // normal map
    vec3 nTS = texture(u_NormalMap, uv).xyz * 2.0 - 1.0;
    nTS.xy *= u_NormalStrength;
    N = normalize(TBN * nTS);

    // metal detail
    vec4 ms = texture(u_MetalSmoothMap, uv);
    float metallic = clamp(u_Metallic * ms.r, 0.0, 1.0);
    float roughness = clamp(1.0 - u_Smoothness * ms.a, 0.03, 1.0);

    // sun (with shadows) + point lights
    vec3 L = normalize(-be_LightDir);
    vec3 color = Shade(N, V, L, be_LightColor * BE_Shadow(vWorldPos, N, L), albedo, metallic, roughness);
    for (int i = 0; i < be_PointLightCount; ++i) {
        vec3 Lp;
        vec3 radiance = BE_PointLight(i, vWorldPos, Lp);
        color += Shade(N, V, Lp, radiance, albedo, metallic, roughness);
    }

    // ambient: soft sky light + a simple reflection of the sky for metals / smooth surfaces
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 Fa = F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N);
    vec3 sky = BE_AmbientLight(R) * 2.2 + be_LightColor * 0.08;   // reflection of the (baked) sky
    float envSpec = (1.0 - roughness) * (1.0 - roughness);        // rough surfaces barely reflect the sky
    color += BE_AmbientLight(N) * albedo * (1.0 - metallic) * (1.0 - Fa) + sky * Fa * envSpec;

    // emission
    color += u_EmissionColor.rgb * pow(texture(u_EmissionMap, uv).rgb, vec3(2.2));

    FragColor = BE_FinishAlpha(BE_ApplyFog(BE_ToneMap(color), vWorldPos), alpha, u_AlphaCutoff, u_Opacity);
}
