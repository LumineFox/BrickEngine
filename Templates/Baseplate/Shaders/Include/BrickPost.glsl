// =============================================================================
//  BrickPost.glsl  -  shared by the post-processing shaders (Shaders/PostProcessing/).
//
//    pp_Source     the picture so far (0..1 colors)
//    pp_Depth      the scene's depth buffer (1.0 = sky / nothing)
//    pp_TexelSize  1 / resolution     pp_Resolution  in pixels     pp_Time  seconds
//    float PP_Luma(color)            brightness of a color
//    vec3  PP_ViewPos(uv)            the surface's position seen from the camera
//    float PP_LinearDepth(uv)        distance from the camera in meters
//    float PP_Hash(p)                cheap random number 0..1
// =============================================================================
uniform sampler2D pp_Source;
uniform sampler2D pp_Depth;
uniform vec2  pp_TexelSize;
uniform vec2  pp_Resolution;
uniform float pp_Time;
uniform mat4  pp_Projection;
uniform mat4  pp_InverseProjection;

float PP_Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 PP_ViewPos(vec2 uv)
{
    float d = texture(pp_Depth, uv).r;
    vec4 p = pp_InverseProjection * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}

float PP_LinearDepth(vec2 uv) { return -PP_ViewPos(uv).z; }

// (no sin(): Vulkan's sin() is only accurate between -pi and pi - see Skybox.glsl)
float PP_Hash(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
