// =============================================================================
//  Uber.glsl  -  most Post Processing effects in one pass (they're all cheap):
//  lens distortion, pixelate, chromatic aberration, bloom, outline,
//  color grading + looks, split toning, posterize and vignette.
//  An effect that's switched off gets 0 for its strength and costs nothing.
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

uniform sampler2D pp_Bloom;
uniform float pp_BloomIntensity;
uniform vec3  pp_BloomTint;
uniform float pp_Aberration;          // 0 = off
uniform float pp_Distortion;          // 0 = off, + barrel, - pincushion
uniform float pp_PixelSize;           // 0 = off
uniform int   pp_ColorGrading;
uniform float pp_Exposure, pp_Contrast, pp_Saturation, pp_Brightness, pp_HueShift, pp_Temperature, pp_Tint;
uniform vec3  pp_ColorFilter;
uniform int   pp_Look;                // 0 none, 1 b&w, 2 sepia, 3 invert, 4 night vision, 5 warm, 6 cold, 7 faded film
uniform float pp_SplitStrength;       // 0 = off
uniform vec3  pp_SplitShadows, pp_SplitHighlights;
uniform float pp_SplitBalance;
uniform float pp_Posterize;           // 0 = off, else number of levels
uniform float pp_Vignette;            // 0 = off
uniform float pp_VignetteSmoothness, pp_VignetteRoundness;
uniform vec3  pp_VignetteColor;
uniform float pp_Outline;             // 0 = off, else thickness in pixels
uniform float pp_OutlineThreshold;
uniform vec4  pp_OutlineColor;

vec3 HueShift(vec3 c, float degrees)  // rotate the hue (YIQ color space)
{
    const mat3 toYIQ = mat3(0.299, 0.596, 0.211, 0.587, -0.274, -0.523, 0.114, -0.322, 0.312);
    const mat3 toRGB = mat3(1.0, 1.0, 1.0, 0.956, -0.272, -1.106, 0.621, -0.647, 1.703);
    vec3 yiq = toYIQ * c;
    float a = radians(degrees), s = sin(a), co = cos(a);
    yiq.yz = vec2(yiq.y * co - yiq.z * s, yiq.y * s + yiq.z * co);
    return toRGB * yiq;
}

vec3 ApplyLook(vec3 c)
{
    float l = PP_Luma(c);
    if (pp_Look == 1) return vec3(l);
    if (pp_Look == 2) return vec3(dot(c, vec3(0.393, 0.769, 0.189)), dot(c, vec3(0.349, 0.686, 0.168)), dot(c, vec3(0.272, 0.534, 0.131)));
    if (pp_Look == 3) return 1.0 - c;
    if (pp_Look == 4) return vec3(0.15, 1.0, 0.25) * pow(l, 0.8) * 1.4 + (PP_Hash(vUV * pp_Resolution + pp_Time) - 0.5) * 0.08;
    if (pp_Look == 5) return c * vec3(1.10, 1.0, 0.82);
    if (pp_Look == 6) return c * vec3(0.86, 0.98, 1.14);
    if (pp_Look == 7) return mix(c, vec3(l), 0.3) * vec3(0.92, 0.88, 0.80) + vec3(0.08, 0.07, 0.05);
    return c;
}

void main()
{
    vec2 uv = vUV;
    float aspect = pp_Resolution.x / pp_Resolution.y;

    // ---- where to read from: lens distortion + pixelate ----
    if (pp_Distortion != 0.0) {
        vec2 d = uv - 0.5;
        vec2 corner = vec2(aspect, 1.0) * 0.5;
        float r2 = dot(d * vec2(aspect, 1.0), d * vec2(aspect, 1.0)) / dot(corner, corner);   // 0 center .. 1 corner
        float k = pp_Distortion;
        uv = 0.5 + d * (1.0 + k * r2) / (k > 0.0 ? 1.0 + k : 1.0);   // barrel keeps the corners in view
    }
    if (pp_PixelSize > 0.0) {
        vec2 cells = pp_Resolution / pp_PixelSize;
        uv = (floor(uv * cells) + 0.5) / cells;
    }
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) { FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }

    // ---- chromatic aberration: red and blue read a little apart ----
    vec3 color;
    if (pp_Aberration > 0.0) {
        vec2 off = (uv - 0.5) * pp_Aberration * 0.02;
        color = vec3(texture(pp_Source, uv + off).r, texture(pp_Source, uv).g, texture(pp_Source, uv - off).b);
    } else {
        color = texture(pp_Source, uv).rgb;
    }

    // ---- bloom ----
    color += texture(pp_Bloom, uv).rgb * pp_BloomIntensity * pp_BloomTint;

    // ---- outline: big jumps in depth between neighbours ----
    if (pp_Outline > 0.0) {
        vec2 t = pp_TexelSize * pp_Outline;
        float z  = PP_LinearDepth(uv);
        float z1 = PP_LinearDepth(uv + vec2( t.x,  t.y)), z2 = PP_LinearDepth(uv + vec2(-t.x, -t.y));
        float z3 = PP_LinearDepth(uv + vec2(-t.x,  t.y)), z4 = PP_LinearDepth(uv + vec2( t.x, -t.y));
        float edge = (abs(z1 - z2) + abs(z3 - z4)) / max(min(z, 500.0), 0.1);
        color = mix(color, pp_OutlineColor.rgb, smoothstep(pp_OutlineThreshold, pp_OutlineThreshold * 1.5, edge) * pp_OutlineColor.a);
    }

    // ---- color grading ----
    if (pp_ColorGrading == 1) {
        color *= exp2(pp_Exposure);
        color *= vec3(1.0 + 0.25 * pp_Temperature, 1.0 - 0.15 * pp_Tint, 1.0 - 0.25 * pp_Temperature);   // white balance
        color.rb *= 1.0 + 0.08 * pp_Tint;
        color *= pp_ColorFilter;
        if (pp_HueShift != 0.0) color = HueShift(color, pp_HueShift);
        color = (color - 0.5) * (1.0 + pp_Contrast) + 0.5;
        color += pp_Brightness * 0.5;
        color = mix(vec3(PP_Luma(color)), color, 1.0 + pp_Saturation);
        color = ApplyLook(max(color, 0.0));
    }

    // ---- split toning: tint the darks and the brights ----
    if (pp_SplitStrength > 0.0) {
        float l = clamp(PP_Luma(color) + pp_SplitBalance * 0.5, 0.0, 1.0);
        vec3 tone = mix(pp_SplitShadows, pp_SplitHighlights, smoothstep(0.0, 1.0, l));
        color = mix(color, color * tone / max(PP_Luma(tone), 0.05), pp_SplitStrength);
    }

    // ---- posterize ----
    if (pp_Posterize > 0.0) color = floor(clamp(color, 0.0, 1.0) * (pp_Posterize - 1.0) + 0.5) / (pp_Posterize - 1.0);

    // ---- vignette ----
    if (pp_Vignette > 0.0) {
        vec2 v = vUV - 0.5;
        v.x *= mix(1.0, aspect, pp_VignetteRoundness);
        float vig = smoothstep(0.95 - pp_VignetteSmoothness * 0.55, 1.05 + pp_VignetteSmoothness * 0.25, length(v) * 1.414);
        color = mix(color, pp_VignetteColor, vig * pp_Vignette);
    }

    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
