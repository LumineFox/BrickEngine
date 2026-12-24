// Vulkan Test Window - vertex shader (see Editor/VulkanTestWindow.cpp)
// Rebuild the embedded copy after editing:  Tools/Shaders/build_vulkan_test.sh
#version 450
layout(push_constant) uniform Push { float time; float aspect; int mode; } pc;
layout(location = 0) out vec3 vColor;
layout(location = 1) out vec2 vUV;

void main()
{
    if (pc.mode == 0) {                                   // one triangle that covers the whole window
        vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
        gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
        vUV = p;
        vColor = vec3(0.0);
        return;
    }
    const vec2 points[3] = vec2[](vec2(0.0, -0.62), vec2(0.56, 0.34), vec2(-0.56, 0.34));
    const vec3 colors[3] = vec3[](vec3(0.88, 0.27, 0.18), vec3(0.98, 0.80, 0.26), vec3(0.22, 0.62, 0.96));
    float a = pc.time;
    vec2 v = mat2(cos(a), sin(a), -sin(a), cos(a)) * points[gl_VertexIndex];
    v.x /= pc.aspect;                                     // stays a nice triangle in any window shape
    gl_Position = vec4(v, 0.0, 1.0);
    vColor = colors[gl_VertexIndex];
    vUV = vec2(0.0);
}
