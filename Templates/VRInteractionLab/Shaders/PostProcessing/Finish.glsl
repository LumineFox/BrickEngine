// =============================================================================
//  Finish.glsl  -  the last Post Processing pass:
//  FXAA anti-aliasing, sharpen, scanlines and film grain (+ a tiny bit of
//  dithering so smooth gradients don't show bands).
// =============================================================================

#type vertex
#version 330 core
out vec2 vUV;
void main()
{
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);   // one triangle covering the screen
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}

#type fragment
#version 330 core
#include "Include/BrickPost.glsl"
in vec2 vUV;
out vec4 FragColor;

uniform int   pp_FXAA;
uniform float pp_Sharpen;          // 0 = off
uniform float pp_Scanlines;        // 0 = off
uniform float pp_ScanlineSize;     // pixels
uniform float pp_Grain;            // 0 = off
uniform float pp_GrainSize;

// FXAA: finds edges by brightness and blends along them
vec3 FXAA(vec2 uv)
{
    vec2 px = pp_TexelSize;
    vec3 rgbNW = texture(pp_Source, uv + vec2(-1.0, -1.0) * px).rgb;
    vec3 rgbNE = texture(pp_Source, uv + vec2( 1.0, -1.0) * px).rgb;
    vec3 rgbSW = texture(pp_Source, uv + vec2(-1.0,  1.0) * px).rgb;
    vec3 rgbSE = texture(pp_Source, uv + vec2( 1.0,  1.0) * px).rgb;
    vec3 rgbM  = texture(pp_Source, uv).rgb;
    float lNW = PP_Luma(rgbNW), lNE = PP_Luma(rgbNE), lSW = PP_Luma(rgbSW), lSE = PP_Luma(rgbSE), lM = PP_Luma(rgbM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE) * (0.25 / 8.0), 1.0 / 128.0);
    float rcpMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcpMin, vec2(-8.0), vec2(8.0)) * px;
    vec3 a = 0.5 * (texture(pp_Source, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(pp_Source, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(pp_Source, uv + dir * -0.5).rgb + texture(pp_Source, uv + dir * 0.5).rgb);
    float lB = PP_Luma(b);
    return (lB < lMin || lB > lMax) ? a : b;
}

void main()
{
    vec3 color = pp_FXAA == 1 ? FXAA(vUV) : texture(pp_Source, vUV).rgb;

    if (pp_Sharpen > 0.0) {
        vec2 t = pp_TexelSize;
        vec3 around = (texture(pp_Source, vUV + vec2(t.x, 0.0)).rgb + texture(pp_Source, vUV - vec2(t.x, 0.0)).rgb +
                       texture(pp_Source, vUV + vec2(0.0, t.y)).rgb + texture(pp_Source, vUV - vec2(0.0, t.y)).rgb) * 0.25;
        color += (color - around) * pp_Sharpen;
    }

    if (pp_Scanlines > 0.0) {
        float line = 0.5 + 0.5 * cos(vUV.y * pp_Resolution.y / pp_ScanlineSize * 3.14159265);
        color *= 1.0 - pp_Scanlines * line;
    }

    vec2 cell = floor(vUV * pp_Resolution / pp_GrainSize);
    if (pp_Grain > 0.0) {
        float n = PP_Hash(cell + fract(pp_Time * 7.31) * 113.0) - 0.5;
        float l = PP_Luma(color);
        color += n * pp_Grain * (1.0 - l * 0.6);          // stronger in the darks, like film
    }
    color += (PP_Hash(vUV * pp_Resolution + 0.37) - 0.5) / 255.0;   // dithering

    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
