// Unlit.glsl - flat color or texture, ignores lights.
// Good for screens (put a Stream Texture .stex in u_Texture), UI-like things, skies.

#type vertex
#version 330 core
#include "Include/BrickVertex.glsl"
out vec2 vUV;
out vec3 vWorldPos;
void main()
{
    vUV = aUV;
    vec4 world = BE_ModelMatrix() * vec4(aPosition, 1.0);
    vWorldPos = world.xyz;
    gl_Position = be_Projection * be_View * world;
}

#type fragment
#version 330 core
#include "Include/BrickLighting.glsl"
in vec2 vUV;
in vec3 vWorldPos;
out vec4 FragColor;
uniform vec4      u_Color = vec4(1.0, 1.0, 1.0, 1.0);
uniform sampler2D u_Texture;
uniform vec2      u_Tiling = vec2(1.0, 1.0);
uniform float     u_Opacity = 1.0;
uniform float     u_AlphaCutoff = 0.5;
void main()
{
    vec4 c = texture(u_Texture, vUV * u_Tiling) * u_Color;
    FragColor = BE_FinishAlpha(BE_ApplyFog(c.rgb, vWorldPos), c.a, u_AlphaCutoff, u_Opacity);
}
