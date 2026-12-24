#include "Rendering/RenderHooks.h"
#include "Graphics/FrameBlock.h"
#include "Core/Log.h"
#include "Graphics/Shader.h"
#include "Graphics/Mesh.h"
#include "Graphics/GL.h"
#include <memory>
#include <string>
#include <limits>
#include <cmath>
#include <algorithm>
#include <vector>

namespace BE {

// Out-of-line destructors: the type info for these interfaces lives in the
// editor executable, so dynamic_cast works the same inside plugin libraries.
IRenderable::~IRenderable() = default;
ILightSource::~ILightSource() = default;
ICameraSource::~ICameraSource() = default;
IPickable::~IPickable() = default;
IGizmoSource::~IGizmoSource() = default;
IEnvironmentSource::~IEnvironmentSource() = default;
IWindowPopup::~IWindowPopup() = default;
IFrameRenderer::~IFrameRenderer() = default;

static unsigned int g_fullscreenVao = 0;

void DrawFullscreenTriangle()
{
    if (!g_fullscreenVao) glGenVertexArrays(1, &g_fullscreenVao);   // empty: positions come from gl_VertexID
    glBindVertexArray(g_fullscreenVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

void ApplySkyUniforms(Shader* s, const SkyContext& c)
{
    s->SetMat4("be_InverseViewProj", c.inverseViewProj);
    s->SetVec3("be_CameraPos", c.cameraPosition);
    s->SetVec3("be_SunDir", glm::normalize(c.sunDirection));
    s->SetVec3("be_SunColor", c.sunColor);
    s->SetFloat("be_Time", c.time);
}

namespace {
    const char* kShadowVS = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
#ifdef BE_SKINNED
layout(location = 3) in vec4 aJoints;
layout(location = 4) in vec4 aWeights;
uniform sampler2D be_JointTexture;
uniform int be_JointCount;
mat4 Joint(float index) {
    int i = clamp(int(index + 0.5), 0, be_JointCount - 1);
    return mat4(texelFetch(be_JointTexture, ivec2(0, i), 0), texelFetch(be_JointTexture, ivec2(1, i), 0),
                texelFetch(be_JointTexture, ivec2(2, i), 0), texelFetch(be_JointTexture, ivec2(3, i), 0));
}
#endif
uniform mat4 be_Model;
uniform mat4 be_LightViewProj;
void main() {
    mat4 m = be_Model;
#ifdef BE_SKINNED
    float total = aWeights.x + aWeights.y + aWeights.z + aWeights.w;
    if (total > 0.0001)
        m = be_Model * (aWeights.x * Joint(aJoints.x) + aWeights.y * Joint(aJoints.y) +
                        aWeights.z * Joint(aJoints.z) + aWeights.w * Joint(aJoints.w));
#endif
    gl_Position = be_LightViewProj * m * vec4(aPosition, 1.0);
}
)";
    const char* kShadowFS = R"(#version 330 core
void main() { }
)";
    std::unique_ptr<Shader> g_shadowStatic, g_shadowSkinned;
}

Shader* ShadowCasterShader(bool skinned)
{
    std::unique_ptr<Shader>& s = skinned ? g_shadowSkinned : g_shadowStatic;
    if (!s) {
        s = std::make_unique<Shader>();
        std::string vs = kShadowVS;
        if (skinned) vs.insert(vs.find('\n') + 1, "#define BE_SKINNED\n");
        s->LoadFromSource(vs, kShadowFS, skinned ? "ShadowCaster [BE_SKINNED]" : "ShadowCaster");
    }
    return s.get();
}

// ============================== PostFX target pool ==============================
namespace PostFX {
struct PoolEntry { PostTarget t; bool hdr = false; bool inUse = false; int idleRuns = 0; };
static std::vector<PoolEntry> g_pool;

static void Destroy(PoolEntry& e)
{
    if (e.t.texture) glDeleteTextures(1, &e.t.texture);
    if (e.t.fbo) glDeleteFramebuffers(1, &e.t.fbo);
    e.t = PostTarget{};
}

// Called by the renderer before each post-processing run: everything becomes free again
void BeginRun()
{
    for (auto& e : g_pool) { if (!e.inUse) ++e.idleRuns; e.inUse = false; }
    // images nobody asked for in a long time (old window sizes) are freed
    for (size_t i = 0; i < g_pool.size();)
        if (g_pool[i].idleRuns > 240) { Destroy(g_pool[i]); g_pool.erase(g_pool.begin() + (long)i); } else ++i;
}

PostTarget Acquire(int w, int h, bool hdr)
{
    w = std::max(1, w); h = std::max(1, h);
    for (auto& e : g_pool)
        if (!e.inUse && e.t.width == w && e.t.height == h && e.hdr == hdr) { e.inUse = true; e.idleRuns = 0; return e.t; }
    PoolEntry e;
    e.hdr = hdr; e.inUse = true;
    e.t.width = w; e.t.height = h;
    glGenTextures(1, &e.t.texture);
    glBindTexture(GL_TEXTURE_2D, e.t.texture);
    glTexImage2D(GL_TEXTURE_2D, 0, hdr ? GL_RGBA16F : GL_RGBA8, w, h, 0, GL_RGBA, hdr ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &e.t.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, e.t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, e.t.texture, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    g_pool.push_back(e);
    return e.t;
}

void Bind(const PostTarget& t)
{
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glViewport(0, 0, t.width, t.height);
}

void BindTexture(int unit, unsigned int texture, bool linear)
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
}

void ReleaseAll()
{
    for (auto& e : g_pool) Destroy(e);
    g_pool.clear();
}
} // namespace PostFX

static unsigned int g_renderPass = 1;
unsigned int RenderPassIndex() { return g_renderPass; }
void         NextRenderPass()  { ++g_renderPass; }

// ---- Bounds + culling ----
void TransformBounds(const mat4& m, const vec3& localMin, const vec3& localMax, vec3& worldMin, vec3& worldMax)
{
    vec3 center = (localMin + localMax) * 0.5f, extent = (localMax - localMin) * 0.5f;
    vec3 c = vec3(m * vec4(center, 1.0f));
    vec3 e = glm::abs(vec3(m[0])) * extent.x + glm::abs(vec3(m[1])) * extent.y + glm::abs(vec3(m[2])) * extent.z;
    worldMin = c - e;
    worldMax = c + e;
}

Frustum Frustum::FromMatrix(const mat4& m)
{
    // rows of the (column-major) matrix; OpenGL clip space: -w <= x, y, z <= w
    vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]), r1(m[0][1], m[1][1], m[2][1], m[3][1]);
    vec4 r2(m[0][2], m[1][2], m[2][2], m[3][2]), r3(m[0][3], m[1][3], m[2][3], m[3][3]);
    Frustum f;
    f.planes[0] = r3 + r0; f.planes[1] = r3 - r0;      // left, right
    f.planes[2] = r3 + r1; f.planes[3] = r3 - r1;      // bottom, top
    f.planes[4] = r3 + r2; f.planes[5] = r3 - r2;      // near, far
    return f;
}

bool Frustum::Intersects(const vec3& min, const vec3& max) const
{
    // a little margin: a box touching the edge stays (no popping from rounding)
    vec3 pad = (max - min) * 0.01f + vec3(0.01f);
    vec3 lo = min - pad, hi = max + pad;
    for (const vec4& p : planes) {
        vec3 v(p.x >= 0.0f ? hi.x : lo.x, p.y >= 0.0f ? hi.y : lo.y, p.z >= 0.0f ? hi.z : lo.z);   // the corner furthest inside
        if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0.0f) return false;
    }
    return true;
}

static const Brick* g_editorSelection = nullptr;
const Brick* EditorSelection()                 { return g_editorSelection; }
void         SetEditorSelection(const Brick* b) { g_editorSelection = b; }

void ReleaseShadowCasterShaders()
{
    ReleaseFrameBlock();
    g_shadowStatic.reset();
    g_shadowSkinned.reset();
    if (g_fullscreenVao) glDeleteVertexArrays(1, &g_fullscreenVao);
    g_fullscreenVao = 0;
}

// ---------------- BrickFrame: per-frame data in one uniform buffer ----------------
static unsigned int g_frameUbo = 0;
static bool g_frameLayoutChecked = false;

void UploadFrameBlock(const RenderContext& ctx)
{
    const RenderView& v = ctx.view;
    const LightEnvironment& l = ctx.lights;
    FrameBlock f{};
    f.view = v.view;
    f.projection = v.projection;
    f.lightViewProj = l.lightViewProj;
    f.cameraPos = v.cameraPosition;      f.time = v.time;
    f.lightDir = glm::normalize(l.sunDir); f.fogMode = l.fogMode;
    f.lightColor = l.sunColor;           f.fogStart = l.fogStart;
    f.ambient = l.ambient;               f.fogEnd = l.fogEnd;
    f.ambientSky = l.ambientSky;         f.fogDensity = l.fogDensity;
    f.ambientGround = l.ambientGround;   f.pointCount = std::min(l.pointCount, (int)LightEnvironment::MaxPointLights);
    f.fogColor = l.fogColor;             f.shadowsOn = (l.sunShadows && l.shadowTexture) ? 1 : 0;
    f.shadowStrength = l.shadowStrength; f.shadowSoftness = l.shadowSoftness;
    for (int i = 0; i < f.pointCount; ++i) {
        f.pointPos[i] = vec4(l.pointPos[i], 0.0f);
        f.pointColor[i] = vec4(l.pointColor[i], 0.0f);
        f.pointRange[i] = vec4(l.pointRange[i], 0.0f, 0.0f, 0.0f);
        f.pointDir[i] = vec4(l.pointDir[i], 0.0f);
        f.pointCone[i] = vec4(l.pointCone[i], 0.0f, 0.0f);
    }
    if (!g_frameUbo) {
        glGenBuffers(1, &g_frameUbo);
        glBindBuffer(GL_UNIFORM_BUFFER, g_frameUbo);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameBlock), nullptr, GL_DYNAMIC_DRAW);
    }
    glBindBuffer(GL_UNIFORM_BUFFER, g_frameUbo);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(FrameBlock), &f);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, g_frameUbo);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

void ReleaseFrameBlock()
{
    if (g_frameUbo) glDeleteBuffers(1, &g_frameUbo);
    g_frameUbo = 0;
}

void VerifyFrameBlockLayout(unsigned int program)
{
    struct Expect { const char* name; int offset; };
    static const Expect fields[] = {
        {"be_View", 0}, {"be_Projection", 64}, {"be_LightViewProj", 128}, {"be_CameraPos", 192}, {"be_Time", 204},
        {"be_LightDir", 208}, {"be_FogMode", 220}, {"be_FogColor", 288}, {"be_ShadowsOn", 300}, {"be_ShadowSoftness", 308},
        {"be_PointLightPos[0]", 320}, {"be_PointLightColor[0]", 448}, {"be_PointLightRange[0]", 576},
        {"be_PointLightDir[0]", 704}, {"be_PointLightCone[0]", 832},
    };
    for (const Expect& e : fields) {
        GLuint index = GL_INVALID_INDEX;
        glGetUniformIndices(program, 1, &e.name, &index);
        if (index == GL_INVALID_INDEX) continue;              // unused fields can be optimised away
        GLint offset = -1;
        glGetActiveUniformsiv(program, 1, &index, GL_UNIFORM_OFFSET, &offset);
        if (offset != e.offset)
            Log::Error("BrickFrame layout mismatch: %s is at byte %d in the shader but %d in FrameBlock.h", e.name, offset, e.offset);
    }
}

void ApplyEngineUniforms(Shader* s, const RenderContext& ctx, const mat4& model)
{
    const RenderView& v = ctx.view;
    const LightEnvironment& l = ctx.lights;
    s->SetMat4("be_Model", model);
    if (s->UsesFrameBlock()) {                    // everything else is already in the BrickFrame buffer
        if (!g_frameLayoutChecked) { g_frameLayoutChecked = true; VerifyFrameBlockLayout(s->Program()); }
        if (l.sunShadows && l.shadowTexture && s->HasUniform("be_ShadowMap")) {
            glActiveTexture(GL_TEXTURE0 + 1);
            glBindTexture(GL_TEXTURE_2D, l.shadowTexture);
            s->SetInt("be_ShadowMap", 1);
        }
        return;
    }
    // Older shaders with plain uniforms: set each one (slower, kept for compatibility)
    s->SetMat4("be_View", v.view);
    s->SetMat4("be_Projection", v.projection);
    s->SetVec3("be_CameraPos", v.cameraPosition);
    s->SetFloat("be_Time", v.time);
    s->SetVec3("be_LightDir", glm::normalize(l.sunDir));
    s->SetVec3("be_LightColor", l.sunColor);
    s->SetVec3("be_Ambient", l.ambient);
    s->SetVec3("be_AmbientSky", l.ambientSky);
    s->SetVec3("be_AmbientGround", l.ambientGround);
    s->SetInt("be_FogMode", l.fogMode);
    if (l.fogMode != 0) {
        s->SetVec3("be_FogColor", l.fogColor);
        s->SetFloat("be_FogStart", l.fogStart);
        s->SetFloat("be_FogEnd", l.fogEnd);
        s->SetFloat("be_FogDensity", l.fogDensity);
    }
    s->SetInt("be_PointLightCount", l.pointCount);
    for (int i = 0; i < l.pointCount; ++i) {
        std::string idx = "[" + std::to_string(i) + "]";
        s->SetVec3(("be_PointLightPos" + idx).c_str(), l.pointPos[i]);
        s->SetVec3(("be_PointLightColor" + idx).c_str(), l.pointColor[i]);
        s->SetFloat(("be_PointLightRange" + idx).c_str(), l.pointRange[i]);
        s->SetVec3(("be_PointLightDir" + idx).c_str(), l.pointDir[i]);
        s->SetVec2(("be_PointLightCone" + idx).c_str(), l.pointCone[i]);
    }
    // Shadows: shaders sample be_ShadowMap (unit 1) with be_LightViewProj
    s->SetInt("be_ShadowsOn", (l.sunShadows && l.shadowTexture) ? 1 : 0);
    if (l.sunShadows && l.shadowTexture && s->HasUniform("be_ShadowMap")) {
        glActiveTexture(GL_TEXTURE0 + 1);
        glBindTexture(GL_TEXTURE_2D, l.shadowTexture);
        s->SetInt("be_ShadowMap", 1);
        s->SetMat4("be_LightViewProj", l.lightViewProj);
        s->SetFloat("be_ShadowStrength", l.shadowStrength);
        s->SetFloat("be_ShadowSoftness", l.shadowSoftness);
    }
}

static bool RayAABB(const vec3& o, const vec3& d, const vec3& mn, const vec3& mx, float& tHit)
{
    float tmin = 0.0f, tmax = std::numeric_limits<float>::max();
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-8f) { if (o[i] < mn[i] || o[i] > mx[i]) return false; continue; }
        float inv = 1.0f / d[i];
        float t1 = (mn[i] - o[i]) * inv, t2 = (mx[i] - o[i]) * inv;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    tHit = tmin;
    return true;
}

static bool RayTriangle(const vec3& o, const vec3& d, const vec3& a, const vec3& b, const vec3& c, float& t)
{
    vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
    float det = glm::dot(e1, p);
    if (std::fabs(det) < 1e-9f) return false;
    float inv = 1.0f / det;
    vec3 s = o - a;
    float u = glm::dot(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    vec3 q = glm::cross(s, e1);
    float v = glm::dot(d, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    t = glm::dot(e2, q) * inv;
    return t > 0.0f;
}

bool RaycastMesh(const Mesh* mesh, const mat4& world, const Ray& ray, float& distance)
{
    if (!mesh) return false;
    // Move the ray into the mesh's local space, test the box, then the triangles.
    mat4 inv = glm::inverse(world);
    vec3 o = vec3(inv * vec4(ray.origin, 1.0f));
    vec3 d = vec3(inv * vec4(ray.direction, 0.0f));
    float tBox;
    if (!RayAABB(o, d, mesh->boundsMin, mesh->boundsMax, tBox)) return false;

    float tBest = std::numeric_limits<float>::max();
    bool hit = false;
    if (mesh->indices.size() / 3 < 200000) {
        for (size_t i = 0; i + 2 < mesh->indices.size(); i += 3) {
            float t;
            if (RayTriangle(o, d, mesh->vertices[mesh->indices[i]].position,
                                  mesh->vertices[mesh->indices[i + 1]].position,
                                  mesh->vertices[mesh->indices[i + 2]].position, t) && t < tBest) { tBest = t; hit = true; }
        }
    } else { tBest = tBox; hit = true; }   // huge mesh: box is close enough for clicking
    if (!hit) return false;
    vec3 worldHit = vec3(world * vec4(o + d * tBest, 1.0f));
    distance = glm::length(worldHit - ray.origin);
    return true;
}

} // namespace BE
