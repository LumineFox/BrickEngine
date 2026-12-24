// =============================================================================
//  AmbientOcclusion.glsl  -  Post Processing > Ambient Occlusion.
//  Pass 0 looks around each pixel in the depth buffer: the more nearby surfaces
//  rise above it, the darker it gets. Pass 1 blurs that and darkens the picture.
//
//  No grain: each pixel of a 4 x 4 block turns its samples by a different, fixed
//  amount (16 turns), and pass 1 averages exactly one 4 x 4 block - so the 16 turns
//  add up to 256 samples and the pattern cancels out. It doesn't change from frame
//  to frame either, so it doesn't crawl when the camera (or a VR headset) moves.
//  Pass 0 keeps each pixel's distance next to its occlusion (green), so the blur
//  reads one image and doesn't work out 16 distances again.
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

uniform int       pp_Pass;
uniform float     pp_AORadius;       // meters
uniform float     pp_AOIntensity;
uniform sampler2D pp_AOTexture;

const int SAMPLES = 16;
// the order of the 16 turns in a 4 x 4 block (neighbours get very different ones)
const int TURN[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);

ivec2 Pixel() { return ivec2(vUV * pp_Resolution); }
vec2  PixelUV(ivec2 p) { return (vec2(p) + 0.5) * pp_TexelSize; }

float ComputeAO(out float distance)
{
    ivec2 pix = Pixel();
    vec2 uv = PixelUV(pix);
    distance = 60000.0;
    if (texture(pp_Depth, uv).r >= 1.0) return 1.0;                 // sky
    vec3 P = PP_ViewPos(uv);
    distance = -P.z;
    // the surface's direction from the neighbours - from the nearer one on each side, so edges stay sharp
    vec3 R = PP_ViewPos(uv + vec2(pp_TexelSize.x, 0.0)), L = PP_ViewPos(uv - vec2(pp_TexelSize.x, 0.0));
    vec3 U = PP_ViewPos(uv + vec2(0.0, pp_TexelSize.y)), D = PP_ViewPos(uv - vec2(0.0, pp_TexelSize.y));
    vec3 dx = abs(R.z - P.z) < abs(P.z - L.z) ? R - P : P - L;
    vec3 dy = abs(U.z - P.z) < abs(P.z - D.z) ? U - P : P - D;
    vec3 N = normalize(cross(dx, dy));
    if (dot(N, P) > 0.0) N = -N;                                      // face the camera
    vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0.0, 1.0, 0.0)) : cross(N, vec3(1.0, 0.0, 0.0)));
    vec3 B = cross(N, T);

    float turn = (float(TURN[(pix.y & 3) * 4 + (pix.x & 3)]) + 0.5) / 16.0;
    float occlusion = 0.0;
    for (int i = 0; i < SAMPLES; ++i) {
        float t = (float(i) + turn) / float(SAMPLES);                 // each pixel also uses other distances
        float a = turn * 6.2831853 + float(i) * 2.3999632;            // golden angle spiral
        a = mod(a + 3.14159265, 6.2831853) - 3.14159265;              // sin/cos only accurate in -pi..pi on Vulkan
        float r = sqrt(t);
        vec3 h = vec3(cos(a) * r, sin(a) * r, sqrt(max(0.0, 1.0 - t)));   // a point in the half-sphere
        vec3 S = P + (T * h.x + B * h.y + N * h.z) * pp_AORadius * mix(0.1, 1.0, t * t);
        vec4 clip = pp_Projection * vec4(S, 1.0);
        vec2 suv = clip.xy / clip.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) continue;
        // the surface that is really there: it hides this pixel only if it rises above it (not the same
        // flat floor or wall - that was the grain), and only if it's near (not a wall far behind)
        vec3 v = PP_ViewPos(suv) - P;
        float dist = length(v);
        float rising = dot(v, N) / max(dist, 1e-4);
        float near = 1.0 - smoothstep(pp_AORadius, pp_AORadius * 2.0, dist);
        occlusion += clamp((rising - 0.1) / 0.6, 0.0, 1.0) * near;
    }
    return 1.0 - occlusion / float(SAMPLES);
}

void main()
{
    if (pp_Pass == 0) { float d; float ao = ComputeAO(d); FragColor = vec4(ao, d, 0.0, 1.0); return; }
    // average one 4 x 4 block (all 16 turns), leaving out pixels much nearer or farther (no dark halos)
    ivec2 pix = Pixel();
    ivec2 last = ivec2(pp_Resolution) - 1;
    float z = texelFetch(pp_AOTexture, clamp(pix, ivec2(0), last), 0).g;
    float ao = 0.0, weight = 0.0;
    for (int y = -2; y < 2; ++y)
        for (int x = -2; x < 2; ++x) {
            vec2 s = texelFetch(pp_AOTexture, clamp(pix + ivec2(x, y), ivec2(0), last), 0).rg;   // occlusion, distance
            float w = 1.0 / (1.0 + 40.0 * abs(s.y - z) / max(z, 1e-3));
            ao += s.x * w;
            weight += w;
        }
    ao = pow(clamp(ao / weight, 0.0, 1.0), pp_AOIntensity);
    FragColor = vec4(texture(pp_Source, vUV).rgb * ao, 1.0);
}
