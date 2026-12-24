// =============================================================================
//  MotionBlur.glsl  -  Post Processing > Motion Blur (camera motion).
//  Finds where each pixel was on screen last frame and blurs along that line.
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

uniform mat4  pp_InverseViewProj;
uniform mat4  pp_PreviousViewProj;
uniform float pp_Strength;

const int SAMPLES = 10;

void main()
{
    float d = texture(pp_Depth, vUV).r;
    vec4 world = pp_InverseViewProj * vec4(vUV * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    world /= world.w;
    vec4 prev = pp_PreviousViewProj * world;
    vec2 prevUV = prev.xy / prev.w * 0.5 + 0.5;
    vec2 velocity = (vUV - prevUV) * pp_Strength;
    float len = length(velocity);
    if (len > 0.06) velocity *= 0.06 / len;            // keep fast spins readable
    vec3 sum = vec3(0.0);
    for (int i = 0; i < SAMPLES; ++i) {
        float t = float(i) / float(SAMPLES - 1) - 0.5;
        sum += texture(pp_Source, vUV + velocity * t).rgb;
    }
    FragColor = vec4(sum / float(SAMPLES), 1.0);
}
