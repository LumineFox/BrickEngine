// =============================================================================
//  DepthOfField.glsl  -  Post Processing > Depth of Field.
//  Things at the focus distance (+/- half the focus range) stay sharp; the
//  farther from it, the blurrier (round "bokeh" blur, up to Max Blur pixels).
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

uniform float pp_FocusDistance;   // meters
uniform float pp_FocusRange;      // meters that stay sharp
uniform float pp_MaxBlur;         // pixels

const int SAMPLES = 48;

// 0 = sharp, 1 = fully blurred
float Blurriness(float z)
{
    return clamp((abs(z - pp_FocusDistance) - pp_FocusRange * 0.5) / pp_FocusRange, 0.0, 1.0);
}

void main()
{
    float z = PP_LinearDepth(vUV);
    float coc = Blurriness(z);
    vec3 sum = texture(pp_Source, vUV).rgb;
    float weight = 1.0;
    for (int i = 0; i < SAMPLES; ++i) {
        float r = sqrt((float(i) + 0.5) / float(SAMPLES));
        float a = mod(float(i) * 2.3999632 + 3.14159265, 6.2831853) - 3.14159265;   // (-pi..pi: Vulkan's sin/cos)
        float radiusPx = r * pp_MaxBlur;
        vec2 suv = vUV + vec2(cos(a), sin(a)) * radiusPx * pp_TexelSize;
        float zs = PP_LinearDepth(suv);
        float cs = Blurriness(zs);
        if (zs > z) cs = min(cs, coc);              // the background can't blur over a sharp object in front
        float w = clamp(cs * pp_MaxBlur - radiusPx + 1.0, 0.0, 1.0);
        sum += texture(pp_Source, suv).rgb * w;
        weight += w;
    }
    FragColor = vec4(sum / weight, 1.0);
}
