// =============================================================================
//  Bloom.glsl  -  Post Processing > Bloom.
//  Pass 0: keep the bright parts (above the threshold) at half size.
//  Pass 1: shrink again (each step makes the glow spread wider).
//  Pass 2: grow back up, blurring, and add the level above.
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
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D pp_Source;
uniform sampler2D pp_Higher;      // pass 2: the bigger image at this level
uniform vec2  pp_TexelSize;       // of pp_Source
uniform int   pp_Pass;
uniform float pp_Threshold;

vec3 Down(vec2 uv)                // 13 samples, smooth and stable
{
    vec2 t = pp_TexelSize;
    vec3 a = texture(pp_Source, uv + t * vec2(-2, -2)).rgb, b = texture(pp_Source, uv + t * vec2(0, -2)).rgb, c = texture(pp_Source, uv + t * vec2(2, -2)).rgb;
    vec3 d = texture(pp_Source, uv + t * vec2(-2,  0)).rgb, e = texture(pp_Source, uv).rgb,                    f = texture(pp_Source, uv + t * vec2(2,  0)).rgb;
    vec3 g = texture(pp_Source, uv + t * vec2(-2,  2)).rgb, h = texture(pp_Source, uv + t * vec2(0,  2)).rgb, i = texture(pp_Source, uv + t * vec2(2,  2)).rgb;
    vec3 j = texture(pp_Source, uv + t * vec2(-1, -1)).rgb, k = texture(pp_Source, uv + t * vec2(1, -1)).rgb;
    vec3 l = texture(pp_Source, uv + t * vec2(-1,  1)).rgb, m = texture(pp_Source, uv + t * vec2(1,  1)).rgb;
    return e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
}

void main()
{
    if (pp_Pass == 0) {
        vec3 c = Down(vUV);
        float bright = max(c.r, max(c.g, c.b));
        float knee = 0.15;                                      // soft start instead of a hard cut
        float soft = clamp(bright - pp_Threshold + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee + 1e-5);
        float keep = max(soft, bright - pp_Threshold) / max(bright, 1e-5);
        FragColor = vec4(c * keep, 1.0);
    } else if (pp_Pass == 1) {
        FragColor = vec4(Down(vUV), 1.0);
    } else {
        vec2 t = pp_TexelSize;                                  // 3x3 tent blur of the smaller image
        vec3 s = texture(pp_Source, vUV).rgb * 4.0;
        s += (texture(pp_Source, vUV + vec2(-t.x, 0)).rgb + texture(pp_Source, vUV + vec2(t.x, 0)).rgb +
              texture(pp_Source, vUV + vec2(0, -t.y)).rgb + texture(pp_Source, vUV + vec2(0, t.y)).rgb) * 2.0;
        s += texture(pp_Source, vUV + vec2(-t.x, -t.y)).rgb + texture(pp_Source, vUV + vec2(t.x, -t.y)).rgb +
             texture(pp_Source, vUV + vec2(-t.x,  t.y)).rgb + texture(pp_Source, vUV + vec2(t.x,  t.y)).rgb;
        FragColor = vec4(s / 16.0 + texture(pp_Higher, vUV).rgb, 1.0);
    }
}
