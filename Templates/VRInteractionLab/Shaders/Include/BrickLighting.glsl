// =============================================================================
//  BrickLighting.glsl  -  shared FRAGMENT-stage code.  #include it inside a
//  "#type fragment" section.  Gives you the engine's lights and helpers:
//
//    be_CameraPos, be_LightDir / be_LightColor (sun), be_Ambient,
//    be_PointLightCount + be_PointLightPos/Color/Range/Dir/Cone[8] (point AND spot lights), be_BlendMode
//    float BE_Shadow(worldPos, N, L)      1 = lit, less = in the sun's shadow
//    vec3  BE_PointLight(i, worldPos, out L)  color reaching worldPos from point/spot light i
//    mat3  BE_TangentFrame(N, worldPos, uv)   for normal / height maps (no tangents needed)
//    vec4  BE_FinishAlpha(color, alpha, cutoff, opacity)   Opaque / Cutout / Transparent
//    vec3  BE_AmbientLight(N)                 ambient for a normal (sky / horizon / ground, from Scene Settings)
//    vec3  BE_ApplyFog(color, worldPos)       fog from Scene Settings (call last, on the final color)
// =============================================================================
#include "Include/BrickFrame.glsl"     // camera, sun, ambient, fog, shadows, point/spot lights (per frame)
uniform int       be_BlendMode;         // 0 opaque, 1 cutout, 2 transparent, 3 additive, 4 multiply (from the Material)
uniform sampler2D be_ShadowMap;

// Soft shadows: 5x5 samples of the shadow map around this point (PCF)
float BE_Shadow(vec3 worldPos, vec3 N, vec3 L)
{
    if (be_ShadowsOn == 0) return 1.0;
    float NdotL = max(dot(N, L), 0.0);
    vec4 lp = be_LightViewProj * vec4(worldPos + N * (0.03 + 0.04 * (1.0 - NdotL)), 1.0);   // normal offset vs. acne
    vec3 p = lp.xyz / lp.w * 0.5 + 0.5;
    if (p.z > 1.0 || p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0) return 1.0;
    float bias = 0.0008;
    vec2 texel = be_ShadowSoftness / vec2(textureSize(be_ShadowMap, 0));
    float lit = 0.0;
    for (int x = -2; x <= 2; ++x)
        for (int y = -2; y <= 2; ++y)
            lit += (p.z - bias <= texture(be_ShadowMap, p.xy + vec2(x, y) * texel).r) ? 1.0 : 0.0;
    lit /= 25.0;
    return mix(1.0, lit, be_ShadowStrength);
}

vec3 BE_PointLight(int i, vec3 worldPos, out vec3 L)
{
    vec3 toLight = be_PointLightPos[i] - worldPos;
    float dist = max(length(toLight), 0.0001);
    L = toLight / dist;
    float falloff = clamp(1.0 - dist / be_PointLightRange[i], 0.0, 1.0);
    // spot cone: full light inside the inner angle, fading to nothing at the outer angle
    float cone = smoothstep(be_PointLightCone[i].x, be_PointLightCone[i].y, dot(-L, be_PointLightDir[i]));
    return be_PointLightColor[i] * falloff * falloff * cone;
}

// Builds tangent / bitangent / normal from screen-space derivatives
// ("cotangent frame"), so normal and height maps work on any mesh.
mat3 BE_TangentFrame(vec3 N, vec3 p, vec2 uv)
{
    vec3 dp1 = dFdx(p), dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-20);
    return mat3(T * invmax, B * invmax, N);
}

vec4 BE_FinishAlpha(vec3 color, float alpha, float cutoff, float opacity)
{
    if (be_BlendMode == 1) { if (alpha < cutoff) discard; return vec4(color, 1.0); }
    if (be_BlendMode == 4) return vec4(mix(vec3(1.0), color, clamp(alpha * opacity, 0.0, 1.0)), 1.0);   // multiply
    if (be_BlendMode >= 2) return vec4(color, clamp(alpha * opacity, 0.0, 1.0));                     // transparent / additive
    return vec4(color, 1.0);
}

vec3 BE_AmbientLight(vec3 N)
{
    float up = N.y;
    return up >= 0.0 ? mix(be_Ambient, be_AmbientSky, up) : mix(be_Ambient, be_AmbientGround, -up);
}

// color is the FINAL (display) color; fog color is linear, so it's gamma-encoded here
vec3 BE_ApplyFog(vec3 color, vec3 worldPos)
{
    if (be_FogMode == 0) return color;
    float dist = length(worldPos - be_CameraPos);
    float f = be_FogMode == 1 ? clamp((dist - be_FogStart) / (be_FogEnd - be_FogStart), 0.0, 1.0)
                              : 1.0 - exp(-pow(be_FogDensity * dist, 2.0));
    return mix(color, pow(be_FogColor, vec3(1.0 / 2.2)), f);
}

// Filmic tone mapping (ACES fit) + gamma: bright lights roll off nicely
vec3 BE_ToneMap(vec3 c)
{
    c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
    return pow(c, vec3(1.0 / 2.2));
}
