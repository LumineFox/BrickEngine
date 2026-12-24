// =============================================================================
//  Skybox.glsl  -  procedural sky for Scene Settings > Sky.
//
//    u_TopColor / u_HorizonColor / u_GroundColor   the gradient
//    u_SunSize, u_SunGlow                         sun disc + halo (follows the
//                                                 Directional Light, its color too)
//    u_Clouds, u_CloudSpeed, u_CloudColor         soft drifting clouds (0 = none)
//    u_Stars                                      stars when the sun is low (0 = none)
//    u_Panorama + u_PanoramaBlend                 optional 360 photo (equirectangular image)
//    u_Exposure                                   overall brightness
//
//  A sky shader draws one triangle over the screen; the engine gives it
//  be_InverseViewProj (to find the view direction), be_SunDir, be_SunColor, be_Time.
//  Scene Settings bakes this sky into the scene's ambient light.
// =============================================================================

#type vertex
#version 330 core
uniform mat4 be_InverseViewProj;
out vec3 vDirection;
void main()
{
    // 3 vertices covering the screen, made from gl_VertexID (no mesh needed)
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
    vec4 farPoint  = be_InverseViewProj * vec4(p, 1.0, 1.0);
    vec4 nearPoint = be_InverseViewProj * vec4(p, -1.0, 1.0);
    vDirection = farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w;
    gl_Position = vec4(p, 0.999, 1.0);
}

#type fragment
#version 330 core
in vec3 vDirection;
out vec4 FragColor;

uniform vec3  be_SunDir;      // direction the sun shines (towards the ground)
uniform vec3  be_SunColor;
uniform float be_Time;

uniform vec4      u_TopColor = vec4(0.22, 0.42, 0.78, 1.0);
uniform vec4      u_HorizonColor = vec4(0.72, 0.82, 0.92, 1.0);
uniform vec4      u_GroundColor = vec4(0.30, 0.28, 0.26, 1.0);
uniform float     u_HorizonSharpness = 3.0;
uniform float     u_SunSize = 0.03;
uniform float     u_SunGlow = 0.35;
uniform float     u_Clouds = 0.45;
uniform float     u_CloudSpeed = 0.01;
uniform vec4      u_CloudColor = vec4(1.0, 1.0, 1.0, 1.0);
uniform float     u_Stars = 0.6;
uniform sampler2D u_Panorama;
uniform float     u_PanoramaBlend = 0.0;
uniform float     u_Exposure = 1.0;

// Colors from the color picker are "display" colors: convert to linear light for the math
vec3 Lin(vec4 c) { return pow(c.rgb, vec3(2.2)); }

// A hash without sin(): Vulkan only promises sin() is accurate between -pi and pi, so a sin() hash of big numbers
// turns blocky on some GPUs (Dave Hoskins' "hash without sine" - same result on every GPU and API)
float Hash(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float Noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1, 0)), u.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), u.x), u.y);
}
float Fbm(vec2 p)
{
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 5; ++i) { v += a * Noise(p); p *= 2.03; a *= 0.5; }
    return v;
}

void main()
{
    vec3 d = normalize(vDirection);
    vec3 toSun = normalize(-be_SunDir);
    float sunHeight = toSun.y;

    // gradient: ground -> horizon -> top
    vec3 color;
    if (d.y >= 0.0) color = mix(Lin(u_HorizonColor), Lin(u_TopColor), pow(clamp(d.y, 0.0, 1.0), 1.0 / u_HorizonSharpness));
    else            color = mix(Lin(u_HorizonColor), Lin(u_GroundColor), clamp(-d.y * u_HorizonSharpness * 2.0, 0.0, 1.0));

    // darker sky at night (sun below the horizon)
    float day = smoothstep(-0.25, 0.15, sunHeight);
    color *= mix(0.08, 1.0, day);

    // optional 360 photo
    if (u_PanoramaBlend > 0.0) {
        vec2 uv = vec2(atan(d.z, d.x) / 6.2831853 + 0.5, asin(clamp(d.y, -1.0, 1.0)) / 3.14159265 + 0.5);
        color = mix(color, pow(texture(u_Panorama, uv).rgb, vec3(2.2)), u_PanoramaBlend);
    }

    // clouds on a dome above the horizon
    if (u_Clouds > 0.0 && d.y > 0.01) {
        vec2 cp = d.xz / (d.y + 0.15) * 1.6 + vec2(be_Time * u_CloudSpeed, be_Time * u_CloudSpeed * 0.4);
        float c = smoothstep(1.0 - u_Clouds, 1.05 - u_Clouds * 0.6, Fbm(cp));
        c *= smoothstep(0.01, 0.2, d.y);
        vec3 cloudLit = Lin(u_CloudColor) * mix(0.25, 1.0, day) * (0.8 + 0.4 * max(dot(d, toSun), 0.0));
        color = mix(color, cloudLit, c * 0.85);
    }

    // stars at night
    if (u_Stars > 0.0 && d.y > 0.0) {
        vec2 sp = vec2(atan(d.z, d.x), asin(d.y)) * 120.0;
        float star = step(0.997, Hash(floor(sp))) * (1.0 - day) * u_Stars;
        color += vec3(star);
    }

    // sun disc + glow (in the light's color)
    float cosA = dot(d, toSun);
    vec3 sun = be_SunColor;
    float disc = smoothstep(1.0 - u_SunSize * 0.02, 1.0 - u_SunSize * 0.015, cosA);
    float glow = pow(max(cosA, 0.0), 1.0 / max(u_SunSize * 0.3, 0.001)) * u_SunGlow + pow(max(cosA, 0.0), 8.0) * u_SunGlow * 0.4;
    color += sun * (disc * 4.0 + glow) * step(-0.05, d.y + 0.05);

    color *= u_Exposure;
    FragColor = vec4(pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2)) , 1.0);
}
