// Vulkan Test Window - fragment shader (see Editor/VulkanTestWindow.cpp)
#version 450
layout(push_constant) uniform Push { float time; float aspect; int mode; } pc;
layout(location = 0) in vec3 vColor;
layout(location = 1) in vec2 vUV;
layout(location = 0) out vec4 outColor;

float Hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

void main()
{
    if (pc.mode != 0) { outColor = vec4(vColor, 1.0); return; }

    // A dim brick wall that slowly scrolls (proves the fragment shader runs every frame)
    vec2 uv = vUV * vec2(pc.aspect, 1.0) * 9.0 + vec2(pc.time * 0.35, 0.0);
    float row = floor(uv.y);
    uv.x = uv.x * 0.5 + mod(row, 2.0) * 0.5;              // bricks are twice as wide as tall, every other row shifted
    vec2 id = floor(uv);
    vec2 cell = fract(uv);
    float mortar = (cell.x < 0.035 || cell.y < 0.07) ? 1.0 : 0.0;
    vec3 brick = vec3(0.46, 0.15, 0.11) * (0.8 + 0.3 * Hash(id + row));
    vec3 color = mix(brick, vec3(0.13, 0.12, 0.12), mortar);
    color *= 0.45 + 0.55 * smoothstep(1.1, 0.15, length(vUV - 0.5));   // darker towards the corners
    outColor = vec4(color, 1.0);
}
