#include "Graphics/DebugDraw.h"
#include "Graphics/GL.h"
#include "Graphics/Shader.h"
#include <cmath>
#include <memory>

namespace BE {

namespace {
    struct LineVertex { vec3 pos; vec4 color; };
    std::vector<LineVertex> g_lines;
    std::vector<LineVertex> g_overlay;
    bool g_inOverlay = false;
    std::unique_ptr<Shader> g_shader;
    unsigned int g_vao = 0, g_vbo = 0;

    const char* kLineVS = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
uniform mat4 be_View;
uniform mat4 be_Projection;
out vec4 vColor;
void main() { vColor = aColor; gl_Position = be_Projection * be_View * vec4(aPos, 1.0); }
)";
    const char* kLineFS = R"(#version 330 core
in vec4 vColor;
out vec4 FragColor;
void main() { FragColor = vColor; }
)";
}

void DebugDraw::Line(const vec3& a, const vec3& b, const vec4& c)
{
    auto& list = g_inOverlay ? g_overlay : g_lines;
    list.push_back({ a, c });
    list.push_back({ b, c });
}

void DebugDraw::BeginOverlay() { g_inOverlay = true; }
void DebugDraw::EndOverlay()   { g_inOverlay = false; }

void DebugDraw::Box(const mat4& m, const vec3& mn, const vec3& mx, const vec4& c)
{
    vec3 p[8];
    for (int i = 0; i < 8; ++i) {
        vec3 local((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
        p[i] = vec3(m * vec4(local, 1.0f));
    }
    const int e[12][2] = { {0,1},{2,3},{4,5},{6,7}, {0,2},{1,3},{4,6},{5,7}, {0,4},{1,5},{2,6},{3,7} };
    for (auto& edge : e) Line(p[edge[0]], p[edge[1]], c);
}

void DebugDraw::Sphere(const vec3& center, float r, const vec4& c, int seg)
{
    const float step = 6.2831853f / (float)seg;
    for (int i = 0; i < seg; ++i) {
        float a0 = step * (float)i, a1 = step * (float)(i + 1);
        Line(center + r * vec3(std::cos(a0), std::sin(a0), 0), center + r * vec3(std::cos(a1), std::sin(a1), 0), c);
        Line(center + r * vec3(std::cos(a0), 0, std::sin(a0)), center + r * vec3(std::cos(a1), 0, std::sin(a1)), c);
        Line(center + r * vec3(0, std::cos(a0), std::sin(a0)), center + r * vec3(0, std::cos(a1), std::sin(a1)), c);
    }
}

void DebugDraw::Grid(float size, float spacing, const vec4& color, const vec4& axisColor)
{
    int n = (int)(size / spacing);
    for (int i = -n; i <= n; ++i) {
        float t = (float)i * spacing;
        bool axis = (i == 0);
        Line(vec3(t, 0, -size), vec3(t, 0, size), axis ? vec4(0.25f, 0.45f, 1.0f, axisColor.a) : color);  // Z axis (blue)
        Line(vec3(-size, 0, t), vec3(size, 0, t), axis ? vec4(1.0f, 0.3f, 0.3f, axisColor.a) : color);    // X axis (red)
    }
}

void DebugDraw::Frustum(const mat4& invViewProj, const vec4& c)
{
    vec3 p[8];
    for (int i = 0; i < 8; ++i) {
        vec4 ndc((i & 1) ? 1.f : -1.f, (i & 2) ? 1.f : -1.f, (i & 4) ? 1.f : -1.f, 1.f);
        vec4 w = invViewProj * ndc;
        p[i] = vec3(w) / w.w;
    }
    const int e[12][2] = { {0,1},{2,3},{4,5},{6,7}, {0,2},{1,3},{4,6},{5,7}, {0,4},{1,5},{2,6},{3,7} };
    for (auto& edge : e) Line(p[edge[0]], p[edge[1]], c);
}

void DebugDraw::Flush(const mat4& view, const mat4& proj, bool depthTest)
{
    if (g_lines.empty() && g_overlay.empty()) return;
    if (!g_shader) {
        g_shader = std::make_unique<Shader>();
        g_shader->LoadFromSource(kLineVS, kLineFS, "DebugDraw");
        glGenVertexArrays(1, &g_vao);
        glGenBuffers(1, &g_vbo);
        glBindVertexArray(g_vao);
        glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LineVertex), (void*)offsetof(LineVertex, pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LineVertex), (void*)offsetof(LineVertex, color));
        glBindVertexArray(0);
    }
    if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    g_shader->Bind();
    g_shader->SetMat4("be_View", view);
    g_shader->SetMat4("be_Projection", proj);
    glBindVertexArray(g_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    if (!g_lines.empty()) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(g_lines.size() * sizeof(LineVertex)), g_lines.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, (GLsizei)g_lines.size());
    }
    if (!g_overlay.empty()) {
        glDisable(GL_DEPTH_TEST);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(g_overlay.size() * sizeof(LineVertex)), g_overlay.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, (GLsizei)g_overlay.size());
    }
    glBindVertexArray(0);
    g_overlay.clear();

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    g_lines.clear();
}

void DebugDraw::Shutdown()
{
    g_shader.reset();
    if (g_vbo) glDeleteBuffers(1, &g_vbo);
    if (g_vao) glDeleteVertexArrays(1, &g_vao);
    g_vao = g_vbo = 0;
    g_lines.clear();
    g_overlay.clear();
}

} // namespace BE
