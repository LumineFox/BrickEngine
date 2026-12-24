#include "Rendering/SceneRenderer.h"
#include "Project/Quality.h"
#include "Graphics/GL.h"
#include "Graphics/Assets.h"
#include "Graphics/Framebuffer.h"
#include "Core/Log.h"
#include <cmath>
#include <limits>
#include <algorithm>
#include <unordered_map>
#include <memory>

namespace BE {
namespace SceneRenderer {

// ---- Shadow map (one for the sun) ----------------------------------------------
namespace {
    int kShadowSize = 2048;
    unsigned int g_shadowFbo = 0, g_shadowTex = 0;

    void EnsureShadowMap(int size)
    {
        if (g_shadowFbo && size == kShadowSize) return;
        if (g_shadowFbo) { glDeleteFramebuffers(1, &g_shadowFbo); glDeleteTextures(1, &g_shadowTex); g_shadowFbo = g_shadowTex = 0; }
        kShadowSize = size;
        glGenTextures(1, &g_shadowTex);
        glBindTexture(GL_TEXTURE_2D, g_shadowTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float white[4] = { 1, 1, 1, 1 };   // outside the map = lit
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, white);
        glGenFramebuffers(1, &g_shadowFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g_shadowFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, g_shadowTex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            Log::Error("Shadow map framebuffer is incomplete - shadows disabled");
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    struct Item { IRenderable* r; Brick* b; };

    // What each scene has to draw, light, look through ... found once and kept until the scene's bricks or
    // components change (Scene::StructureVersion) - instead of searching every component every frame.
    // In hierarchy order, like the old search, so drawing order and results stay the same.
    template<class T> struct Found { T* i; Component* c; Brick* b; };
    struct SceneLists {
        uint64_t version = 0;
        std::vector<Found<IRenderable>>        renderables;
        std::vector<Found<ILightSource>>       lights;
        std::vector<Found<IEnvironmentSource>> environments;
        std::vector<Found<ICameraSource>>      cameras;
        std::vector<Found<IFrameRenderer>>     frameRenderers;
        std::vector<Found<IGizmoSource>>       gizmos;
    };
    std::unordered_map<const Scene*, SceneLists> g_lists;

    const SceneLists& ListsFor(const Scene& scene)
    {
        SceneLists& L = g_lists[&scene];
        if (L.version == scene.StructureVersion()) return L;
        if (g_lists.size() > 32) {                       // scenes come and go (popups, Play mode copies)
            for (auto it = g_lists.begin(); it != g_lists.end();) it = (it->first == &scene) ? std::next(it) : g_lists.erase(it);
        }
        SceneLists& M = g_lists[&scene];
        M = SceneLists();
        for (Brick* b : scene.AllBricksCached())
            for (auto& comp : b->GetComponents()) {
                Component* c = comp.get();
                if (auto* x = dynamic_cast<IRenderable*>(c))        M.renderables.push_back({ x, c, b });
                if (auto* x = dynamic_cast<ILightSource*>(c))       M.lights.push_back({ x, c, b });
                if (auto* x = dynamic_cast<IEnvironmentSource*>(c)) M.environments.push_back({ x, c, b });
                if (auto* x = dynamic_cast<ICameraSource*>(c))      M.cameras.push_back({ x, c, b });
                if (auto* x = dynamic_cast<IFrameRenderer*>(c))     M.frameRenderers.push_back({ x, c, b });
                if (auto* x = dynamic_cast<IGizmoSource*>(c))       M.gizmos.push_back({ x, c, b });
            }
        M.version = scene.StructureVersion();
        return M;
    }
    template<class T> bool Live(const Found<T>& f) { return f.c->enabled && f.b->IsActiveInHierarchy(); }

    // Lists Render() fills every frame, kept so they don't need new memory each time (one set per nesting level,
    // in case something draws a view from inside a view)
    struct Keyed { Item it; int layer; float dist; };
    struct Sorted { Item it; uint64_t key; };
    struct Scratch { std::vector<Item> items, transparent; std::vector<Sorted> opaque; std::vector<Keyed> keyed; };
    std::vector<std::unique_ptr<Scratch>> g_scratch;
    int g_depth = 0;
    struct ScratchScope {
        Scratch& s;
        ScratchScope() : s(Acquire()) {}
        ~ScratchScope() { --g_depth; }
        static Scratch& Acquire() {
            if ((int)g_scratch.size() <= g_depth) g_scratch.push_back(std::make_unique<Scratch>());
            Scratch& sc = *g_scratch[(size_t)g_depth++];
            sc.items.clear(); sc.opaque.clear(); sc.transparent.clear(); sc.keyed.clear();
            return sc;
        }
    };
}

static void RenderShadowMap(const std::vector<Item>& items, const RenderView& rv, LightEnvironment& lights)
{
    int size = lights.shadowMapSize;
    if (size != 1024 && size != 2048 && size != 4096) size = 2048;
    EnsureShadowMap(size);

    // Keep shadows sharp near the camera: the map covers a box around the
    // point in front of the camera, sized by the light's Shadow Distance.
    mat4 invView = glm::inverse(rv.view);
    vec3 camForward = -vec3(invView[2]);
    float d = lights.shadowDistance;
    vec3 center = rv.cameraPosition + camForward * (d * 0.4f);
    float texel = (2.0f * d) / (float)kShadowSize;
    vec3 dir = glm::normalize(lights.sunDir);
    vec3 up = std::fabs(dir.y) > 0.99f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    mat4 lightView = glm::lookAt(center - dir * d * 2.0f, center, up);
    // snap to whole texels so shadows don't shimmer while the camera moves
    vec4 c = lightView * vec4(center, 1.0f);
    vec2 snap = glm::floor(vec2(c) / texel) * texel - vec2(c);
    lightView = glm::translate(mat4(1.0f), vec3(snap, 0.0f)) * lightView;
    mat4 lightProj = glm::ortho(-d, d, -d, d, 0.01f, d * 4.0f);
    lights.lightViewProj = lightProj * lightView;
    lights.shadowTexture = g_shadowTex;

    GLint prevFbo = 0, prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    glBindFramebuffer(GL_FRAMEBUFFER, g_shadowFbo);
    glViewport(0, 0, kShadowSize, kShadowSize);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);   // thin/open meshes cast shadows from both sides
    ShadowContext sc{ lights.lightViewProj };
    Frustum lightBox = Frustum::FromMatrix(lights.lightViewProj);
    vec3 bmin, bmax;
    for (const Item& it : items) {
        if (it.r->IsTransparent()) continue;
        if (it.r->WorldBounds(bmin, bmax) && !lightBox.Intersects(bmin, bmax)) continue;   // can't cast into the map
        it.r->RenderShadow(sc);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
}

// ---- 4) Post-processing: Scene Settings draws its effects, we copy the result back ----
static std::unordered_map<const Framebuffer*, mat4> g_prevViewProj;   // per view, for motion blur

static void RunPostProcess(IEnvironmentSource& env, const RenderView& rv)
{
    const Framebuffer& fb = *rv.target;
    PostProcessContext ctx;
    ctx.sceneColor = fb.ColorTexture();
    ctx.sceneDepth = fb.DepthTexture();
    ctx.width = fb.Width();
    ctx.height = fb.Height();
    ctx.view = rv.view;
    ctx.projection = rv.projection;
    ctx.cameraPosition = rv.cameraPosition;
    ctx.time = rv.time;
    mat4 viewProj = rv.projection * rv.view;
    auto it = g_prevViewProj.find(&fb);
    ctx.previousViewProj = it != g_prevViewProj.end() ? it->second : viewProj;
    g_prevViewProj[&fb] = viewProj;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    PostFX::BeginRun();
    PostTarget result;
    if (env.RenderPostProcess(ctx, result) && result.fbo) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, result.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb.Handle());
        glBlitFramebuffer(0, 0, result.width, result.height, 0, 0, fb.Width(), fb.Height(), GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    fb.Bind();                         // back to the view (the editor draws gizmos on top)
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
}

static ExtraPass g_worldUIPass = nullptr;
void SetWorldUIPass(ExtraPass pass) { g_worldUIPass = pass; }

// ---- Shared shadows (a headset's eyes) + the mirror (an eye in the Game view) ----
namespace {
    bool g_shareShadows = false, g_haveSharedShadows = false;
    mat4 g_sharedLightViewProj { 1.0f };
    int  g_sharedShadowSize = 0;
    unsigned int g_mirrorTexture = 0;
    int  g_mirrorWidth = 0, g_mirrorHeight = 0;
}
void BeginSharedShadows() { g_shareShadows = true; g_haveSharedShadows = false; }
void EndSharedShadows()   { g_shareShadows = false; g_haveSharedShadows = false; }
void SetMirror(unsigned int texture, int width, int height) { g_mirrorTexture = texture; g_mirrorWidth = width; g_mirrorHeight = height; }
bool TakeMirror(unsigned int& texture, int& width, int& height)
{
    if (!g_mirrorTexture || g_mirrorWidth < 1 || g_mirrorHeight < 1) return false;
    texture = g_mirrorTexture; width = g_mirrorWidth; height = g_mirrorHeight;
    g_mirrorTexture = 0;                               // (this frame only: next frame it's set again, or the view draws)
    return true;
}

void Render(const Scene& scene, const RenderView& rv)
{
    NextRenderPass();
    const SceneLists& lists = ListsFor(scene);

    // Lights + everything that draws + the scene environment (Scene Settings)
    LightEnvironment lights;
    ScratchScope scratch;
    std::vector<Item>& items = scratch.s.items;
    IEnvironmentSource* env = nullptr;
    for (const auto& f : lists.lights)       if (Live(f)) f.i->AddToLighting(lights);
    for (const auto& f : lists.renderables)  if (Live(f)) items.push_back({ f.i, f.b });
    for (const auto& f : lists.environments) if (Live(f)) { env = f.i; break; }
    if (env) {
        if (env->WantsBake()) {
            vec3 sky, equator, ground;
            if (BakeSkyAmbient(*env, lights, sky, equator, ground)) env->OnBaked(sky, equator, ground);
        }
        env->ApplyEnvironment(lights);
    }

    // Quality (a game's Settings.json): shadows off, a smaller map or a different reach
    const QualityLevel& quality = Quality::Get();
    if (!quality.shadows) lights.sunShadows = false;
    {
        static const int sizes[3] = { 1024, 2048, 4096 };
        int most = sizes[std::max(0, std::min(2, quality.shadowResolution))];
        if (lights.shadowMapSize > most) lights.shadowMapSize = most;
        lights.shadowDistance *= quality.shadowDistance;
    }

    // 1) Shadow map from the sun (the second eye of a headset uses the first eye's)
    if (lights.haveSun && lights.sunShadows && !rv.wireframe) {
        if (g_shareShadows && g_haveSharedShadows && g_sharedShadowSize == lights.shadowMapSize && g_shadowTex) {
            lights.lightViewProj = g_sharedLightViewProj;
            lights.shadowTexture = g_shadowTex;
        } else {
            RenderShadowMap(items, rv, lights);
            if (g_shareShadows) { g_haveSharedShadows = true; g_sharedLightViewProj = lights.lightViewProj; g_sharedShadowSize = lights.shadowMapSize; }
        }
    }
    else lights.sunShadows = false;

    vec4 clear = (env && rv.drawSky && !env->HasSky()) ? env->BackgroundColor() : rv.clearColor;
    glClearColor(clear.r, clear.g, clear.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Sky first, behind everything
    if (env && rv.drawSky && env->HasSky() && !rv.wireframe) {
        SkyContext sc;
        sc.inverseViewProj = InverseViewProj(rv.projection, rv.view);
        sc.cameraPosition = rv.cameraPosition;
        sc.sunDirection = lights.sunDir;
        sc.sunColor = lights.haveSun ? lights.sunColor : vec3(0.0f);
        sc.time = rv.time;
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        env->RenderSky(sc);
        glDepthMask(GL_TRUE);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glPolygonMode(GL_FRONT_AND_BACK, rv.wireframe ? GL_LINE : GL_FILL);

    RenderContext ctx{ rv, lights };
    UploadFrameBlock(ctx);              // camera, lights, fog, shadows: once for this view, shared by every object

    // 2) Opaque, grouped by shader + material (bricks sharing a .mat are drawn together).
    //    Whatever is outside the camera's view isn't drawn.
    std::vector<Item>& transparent = scratch.s.transparent;
    std::vector<Sorted>& opaque = scratch.s.opaque;
    Frustum view = Frustum::FromMatrix(rv.projection * rv.view);
    vec3 bmin, bmax;
    for (const Item& it : items) {
        if (it.r->WorldBounds(bmin, bmax) && !view.Intersects(bmin, bmax)) continue;
        if (it.r->IsTransparent()) transparent.push_back(it);
        else opaque.push_back({ it, it.r->SortKey() });          // the key once per thing, not once per comparison
    }
    std::stable_sort(opaque.begin(), opaque.end(), [](const Sorted& a, const Sorted& b) { return a.key < b.key; });
    for (const Sorted& o : opaque) o.it.r->Render(ctx);

    // 3) Transparent: lower layer first; inside a layer, far-to-near
    if (!transparent.empty()) {
        std::vector<Keyed>& keyed = scratch.s.keyed;     // layer + distance worked out once per thing, not per comparison
        for (const Item& it : transparent) keyed.push_back({ it, it.r->TransparencyLayer(), glm::length(it.b->WorldPosition() - rv.cameraPosition) });
        std::stable_sort(keyed.begin(), keyed.end(), [](const Keyed& a, const Keyed& b) {
            if (a.layer != b.layer) return a.layer < b.layer;
            return a.dist > b.dist;
        });
        for (size_t i = 0; i < keyed.size(); ++i) transparent[i] = keyed[i].it;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        for (const Item& it : transparent) it.r->Render(ctx);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glDisable(GL_CULL_FACE);

    // World-space UI layers (drawn by the editor)
    if (g_worldUIPass && !rv.wireframe) g_worldUIPass(scene, ctx);

    glActiveTexture(GL_TEXTURE0);
    glUseProgram(0);

    // 4) Post-processing (Scene Settings > Use Post Processing)
    if (env && rv.target && rv.postProcess && quality.postProcessing && !rv.wireframe && env->WantsPostProcess()) RunPostProcess(*env, rv);
}

// ---- Baking: look at the sky in 6 directions and average it into 3 ambient colors ----
bool BakeSkyAmbient(IEnvironmentSource& env, const LightEnvironment& lights, vec3& sky, vec3& equator, vec3& ground)
{
    if (!env.HasSky()) return false;
    const int N = 32;
    GLint prevFbo = 0, prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevViewport);

    Framebuffer fb;
    fb.Resize(N, N);
    const vec3 dirs[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    const vec3 ups[6]  = { {0,1,0}, {0,1,0}, {0,0,-1}, {0,0,1}, {0,1,0}, {0,1,0} };
    mat4 proj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    std::vector<unsigned char> px((size_t)N * N * 4);
    vec3 sum[3] = { vec3(0.0f), vec3(0.0f), vec3(0.0f) };
    float weight[3] = { 0, 0, 0 };

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    for (int f = 0; f < 6; ++f) {
        mat4 view = glm::lookAt(vec3(0.0f), dirs[f], ups[f]);
        SkyContext sc;
        sc.inverseViewProj = InverseViewProj(proj, view);
        sc.sunDirection = lights.sunDir;
        sc.sunColor = lights.haveSun ? lights.sunColor : vec3(0.0f);
        fb.Bind();
        glClear(GL_COLOR_BUFFER_BIT);
        env.RenderSky(sc);
        glReadPixels(0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        mat4 inv = InverseViewProj(proj, view);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                vec4 p = inv * vec4((x + 0.5f) / N * 2.0f - 1.0f, (y + 0.5f) / N * 2.0f - 1.0f, 1.0f, 1.0f);
                vec3 d = glm::normalize(vec3(p) / p.w);
                const unsigned char* c = &px[((size_t)y * N + x) * 4];
                vec3 linear = glm::pow(vec3(c[0], c[1], c[2]) / 255.0f, vec3(2.2f));   // sky output is gamma-encoded
                float wSky = std::max(d.y, 0.0f), wGround = std::max(-d.y, 0.0f), wEq = 1.0f - std::fabs(d.y);
                sum[0] += linear * wSky;    weight[0] += wSky;
                sum[1] += linear * wEq;     weight[1] += wEq;
                sum[2] += linear * wGround; weight[2] += wGround;
            }
    }
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);

    sky     = weight[0] > 0 ? sum[0] / weight[0] : vec3(0.0f);
    equator = weight[1] > 0 ? sum[1] / weight[1] : vec3(0.0f);
    ground  = weight[2] > 0 ? sum[2] / weight[2] : vec3(0.0f);
    Log::Info("Baked environment lighting: sky (%.2f %.2f %.2f)  horizon (%.2f %.2f %.2f)  ground (%.2f %.2f %.2f)",
              sky.r, sky.g, sky.b, equator.r, equator.g, equator.b, ground.r, ground.g, ground.b);
    return true;
}

ICameraSource* FindMainCamera(const Scene& scene)
{
    ICameraSource* best = nullptr;
    for (const auto& f : ListsFor(scene).cameras) {
        if (!Live(f)) continue;
        if (f.i->StreamTarget().empty() && (!best || f.i->CameraDepth() > best->CameraDepth())) best = f.i;
    }
    return best;
}

void RenderStreamCameras(const Scene& scene, double time, bool playing)
{
    std::vector<Found<ICameraSource>> cameras = ListsFor(scene).cameras;   // a copy: drawing must not pull it away
    for (const auto& f : cameras) {
            if (!Live(f)) continue;
            ICameraSource* cam = f.i;
            std::string target = cam->StreamTarget();
            if (target.empty()) continue;
            StreamTexture* st = Assets::GetStreamTexture(target);
            if (!st) continue;
            float fps = cam->FrameRate();            // the camera's own Frame Rate wins...
            if (fps <= 0.0f) fps = st->frameRate;    // ...else the Stream Texture's (0 = every frame)
            if (fps > 0.0f && time - st->lastStreamTime < 1.0 / fps) continue;   // not time for a new frame yet
            st->lastStreamTime = time;

            int w = cam->ResolutionWidth()  > 0 ? cam->ResolutionWidth()  : st->width;
            int h = cam->ResolutionHeight() > 0 ? cam->ResolutionHeight() : st->height;
            Framebuffer& fb = st->BeginStream(w, h);
            CameraView cv = cam->GetCameraView((float)fb.Width() / (float)fb.Height());
            RenderView rv;
            rv.view = cv.view;
            rv.projection = cv.projection;
            rv.cameraPosition = cv.position;
            rv.clearColor = cv.clearColor;
            rv.drawSky = cv.drawSky;
            rv.time = playing ? scene.Time() : 0.0f;
            rv.target = &fb;
            Render(scene, rv);
            st->EndStream();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // components that draw the scene themselves (the VR Rig: one picture per eye for the headset)
    std::vector<IFrameRenderer*> frameRenderers;
    for (const auto& f : ListsFor(scene).frameRenderers) if (Live(f)) frameRenderers.push_back(f.i);
    for (IFrameRenderer* fr : frameRenderers) fr->RenderFrame(scene, time, playing);
}

Brick* Pick(const Scene& scene, const Ray& ray)
{
    Brick* best = nullptr;
    float bestDist = std::numeric_limits<float>::max();

    for (Brick* b : scene.AllBricks()) {
        if (!b->IsActiveInHierarchy() || b->hideInExplorer) continue;
        bool hasPickable = false;
        for (auto& c : b->GetComponents()) {
            auto* p = dynamic_cast<IPickable*>(c.get());
            if (!p || !c->enabled) continue;
            hasPickable = true;
            float d;
            if (p->Raycast(ray, d) && d < bestDist) { bestDist = d; best = b; }
        }
        if (hasPickable) continue;

        // Bricks without a mesh (empty, camera, light): small clickable sphere
        vec3 center = b->WorldPosition();
        vec3 oc = ray.origin - center;
        float bq = glm::dot(oc, ray.direction);
        float cq = glm::dot(oc, oc) - 0.3f * 0.3f;
        float disc = bq * bq - cq;
        if (disc < 0.0f) continue;
        float t = -bq - std::sqrt(disc);
        if (t > 0.0f && t < bestDist) { bestDist = t; best = b; }
    }
    return best;
}

void DrawGizmos(const Scene& scene, const Brick* selected)
{
    std::vector<Found<IGizmoSource>> gizmos = ListsFor(scene).gizmos;      // (switched-off components too, as before)
    for (const auto& f : gizmos)
        if (f.b->IsActiveInHierarchy()) f.i->DrawGizmos(f.b == selected);
}

void Shutdown()
{
    if (g_shadowFbo) glDeleteFramebuffers(1, &g_shadowFbo);
    if (g_shadowTex) glDeleteTextures(1, &g_shadowTex);
    g_shadowFbo = g_shadowTex = 0;
    ReleaseShadowCasterShaders();
    PostFX::ReleaseAll();
    g_prevViewProj.clear();
    g_lists.clear();
}

} // namespace SceneRenderer
} // namespace BE
