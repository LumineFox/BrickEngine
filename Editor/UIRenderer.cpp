#include "UIRenderer.h"
#include "Scene/Scene.h"
#include "Rendering/SceneRenderer.h"
#include "Graphics/Assets.h"
#include "Graphics/Texture.h"
#include "Graphics/StreamTexture.h"
#include "Graphics/Framebuffer.h"
#include "Graphics/Shader.h"
#include "Graphics/DebugDraw.h"
#include "Graphics/GL.h"
#include "backends/imgui_impl_opengl3.h"
#include <unordered_map>
#include <memory>
#include <algorithm>
#include <cmath>

namespace BE {
namespace UIRender {

static ImU32 Col(const vec4& c)
{
    return ImGui::ColorConvertFloat4ToU32(ImVec4(std::clamp(c.r, 0.0f, 1.0f), std::clamp(c.g, 0.0f, 1.0f),
                                                 std::clamp(c.b, 0.0f, 1.0f), std::clamp(c.a, 0.0f, 1.0f)));
}

// An image file or a .stex (camera stream / video). Both are stored bottom row first (OpenGL).
static bool ImageTexture(const std::string& path, ImTextureID& id, vec2& size)
{
    if (path.empty()) return false;
    if (Assets::IsStreamTexture(path)) {
        StreamTexture* st = Assets::GetStreamTexture(path);
        if (!st || !st->ColorTexture()) return false;
        id = (ImTextureID)(intptr_t)st->ColorTexture();
        size = vec2((float)st->width, (float)st->height);
        return true;
    }
    Texture* t = Assets::GetTexture(path);
    if (!t || !t->Id()) return false;
    id = (ImTextureID)(intptr_t)t->Id();
    size = vec2((float)std::max(1, t->sourceWidth), (float)std::max(1, t->sourceHeight));
    return true;
}

static void DrawText(ImDrawList* dl, const UIElement& e, ImVec2 min, ImVec2 max, float scale, float leftPad)
{
    if (e.text.empty() || e.textColor.a <= 0.0f) return;
    ImFont* font = ImGui::GetFont();
    float size = std::max(1.0f, e.fontSize * scale);
    float wrap = std::max(1.0f, max.x - min.x - leftPad);
    ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, wrap, e.text.c_str());
    float x = min.x + leftPad;
    if (e.align == (int)UIAlign::Center) x = min.x + leftPad + (wrap - ts.x) * 0.5f;
    if (e.align == (int)UIAlign::Right)  x = max.x - ts.x;
    float y = min.y + ((max.y - min.y) - ts.y) * 0.5f;
    ImVec4 clip(min.x, min.y, max.x, max.y);
    dl->AddText(font, size, ImVec2(std::floor(x), std::floor(y)), Col(e.textColor), e.text.c_str(), nullptr, wrap, &clip);
}

static void DrawImage(ImDrawList* dl, const UIElement& e, ImVec2 min, ImVec2 max, float rounding, const vec4& tint)
{
    ImTextureID tex; vec2 texSize;
    if (!ImageTexture(e.image, tex, texSize)) return;
    if (e.preserveAspect && texSize.x > 0 && texSize.y > 0) {
        float w = max.x - min.x, h = max.y - min.y;
        float s = std::min(w / texSize.x, h / texSize.y);
        ImVec2 sz(texSize.x * s, texSize.y * s);
        min = ImVec2(min.x + (w - sz.x) * 0.5f, min.y + (h - sz.y) * 0.5f);
        max = ImVec2(min.x + sz.x, min.y + sz.y);
    }
    dl->AddImageRounded(ImTextureRef(tex), min, max, ImVec2(0, 1), ImVec2(1, 0), Col(tint), rounding);
}

static void DrawElement(ImDrawList* dl, const UIElement& e, ImVec2 o, float s)
{
    if (!e.visible) return;
    ImVec2 min(o.x + e.rect.min.x * s, o.y + e.rect.min.y * s);
    ImVec2 max(o.x + e.rect.max.x * s, o.y + e.rect.max.y * s);
    float r = e.cornerRadius * s;
    const bool active = e.interactable || !e.IsInteractive();
    auto dim = [&](vec4 c) { if (!active) c.a *= 0.5f; return c; };

    vec4 bg = e.color;
    if (e.IsInteractive() && e.interactable && e.Type() != UIType::Slider) {
        if (e.pressed) bg = e.pressedColor;
        else if (e.hovered) bg = e.hoverColor;
    }

    switch (e.Type()) {
        case UIType::Panel:
        case UIType::Button:
            if (bg.a > 0.0f) dl->AddRectFilled(min, max, Col(dim(bg)), r);
            if (!e.image.empty()) DrawImage(dl, e, min, max, r, dim(vec4(1.0f)));
            if (e.Type() == UIType::Button) DrawText(dl, e, min, max, s, 0.0f);
            break;
        case UIType::Text:
            if (e.color.a > 0.0f) dl->AddRectFilled(min, max, Col(e.color), r);
            DrawText(dl, e, min, max, s, 0.0f);
            break;
        case UIType::Image:
            if (e.image.empty()) {                       // no picture yet: show a placeholder
                dl->AddRectFilled(min, max, Col(vec4(e.color.r, e.color.g, e.color.b, e.color.a * 0.25f)), r);
                dl->AddLine(min, max, Col(vec4(1, 1, 1, 0.3f)), 1.0f);
                dl->AddLine(ImVec2(min.x, max.y), ImVec2(max.x, min.y), Col(vec4(1, 1, 1, 0.3f)), 1.0f);
            } else {
                DrawImage(dl, e, min, max, r, e.color);
            }
            break;
        case UIType::Toggle: {
            float h = max.y - min.y, box = h * 0.8f;
            ImVec2 bmin(min.x + (h - box) * 0.5f, min.y + (h - box) * 0.5f), bmax(bmin.x + box, bmin.y + box);
            dl->AddRectFilled(bmin, bmax, Col(dim(bg)), r);
            if (e.isOn) {
                float inset = box * 0.22f;
                dl->AddRectFilled(ImVec2(bmin.x + inset, bmin.y + inset), ImVec2(bmax.x - inset, bmax.y - inset), Col(dim(e.accentColor)), r * 0.6f);
            }
            if (e.borderWidth > 0.0f) dl->AddRect(bmin, bmax, Col(e.borderColor), r, 0, e.borderWidth * s);
            DrawText(dl, e, min, max, s, h + 6.0f * s);
            return;                                      // border drawn on the box only
        }
        case UIType::Slider: {
            float h = max.y - min.y, track = std::max(2.0f, h * 0.35f), cy = (min.y + max.y) * 0.5f;
            ImVec2 tmin(min.x, cy - track * 0.5f), tmax(max.x, cy + track * 0.5f);
            dl->AddRectFilled(tmin, tmax, Col(dim(e.color)), std::min(r, track * 0.5f));
            float x = min.x + (max.x - min.x) * e.Normalized();
            if (x > tmin.x) dl->AddRectFilled(tmin, ImVec2(x, tmax.y), Col(dim(e.accentColor)), std::min(r, track * 0.5f));
            float knob = h * 0.5f;
            vec4 handle = e.handleColor;
            if (e.pressed) handle = glm::mix(handle, e.pressedColor, 0.35f);
            else if (e.hovered) handle = glm::mix(handle, e.hoverColor, 0.25f);
            dl->AddCircleFilled(ImVec2(x, cy), knob, Col(dim(handle)));
            if (e.borderWidth > 0.0f) dl->AddCircle(ImVec2(x, cy), knob, Col(e.borderColor), 0, e.borderWidth * s);
            break;
        }
    }
    if (e.borderWidth > 0.0f && e.Type() != UIType::Slider && e.Type() != UIType::Text)
        dl->AddRect(min, max, Col(e.borderColor), r, 0, e.borderWidth * s);

    for (auto& c : e.children) DrawElement(dl, *c, o, s);
}

void DrawLayer(ImDrawList* dl, const UILayer& layer, ImVec2 origin, float scale)
{
    if (!layer.visible) return;
    for (auto& e : layer.elements) DrawElement(dl, *e, origin, scale);
}

void DrawSelection(ImDrawList* dl, const UIElement& e, ImVec2 o, float s, bool handle)
{
    ImVec2 min(o.x + e.rect.min.x * s, o.y + e.rect.min.y * s), max(o.x + e.rect.max.x * s, o.y + e.rect.max.y * s);
    dl->AddRect(ImVec2(min.x - 1, min.y - 1), ImVec2(max.x + 1, max.y + 1), IM_COL32(0, 0, 0, 160), 0, 0, 3.0f);
    dl->AddRect(ImVec2(min.x - 1, min.y - 1), ImVec2(max.x + 1, max.y + 1), IM_COL32(255, 150, 40, 255), 0, 0, 1.5f);
    if (handle) {
        float h = kHandleSize;
        dl->AddRectFilled(ImVec2(max.x - h * 0.5f, max.y - h * 0.5f), ImVec2(max.x + h * 0.5f, max.y + h * 0.5f), IM_COL32(255, 150, 40, 255));
        dl->AddRect(ImVec2(max.x - h * 0.5f, max.y - h * 0.5f), ImVec2(max.x + h * 0.5f, max.y + h * 0.5f), IM_COL32(0, 0, 0, 200));
    }
}

// ============================ world layers ==================================
namespace {
    struct Target { const Scene* scene; std::unique_ptr<Framebuffer> fb; };
    std::unordered_map<uint64_t, Target> g_targets;                          // layer id -> its texture
    std::unique_ptr<ImDrawList> g_list;
    std::unique_ptr<Shader> g_shader;
    unsigned int g_vao = 0, g_vbo = 0;

    const char* kQuadVS = R"(#version 330 core
layout(location = 0) in vec2 aPos;          // 0..1 across the canvas, y down
uniform mat4 uMVP;
uniform vec2 uCanvas;
out vec2 vUV;
void main() {
    vUV = vec2(aPos.x, 1.0 - aPos.y);        // the texture's top row is the canvas's top
    gl_Position = uMVP * vec4(aPos * uCanvas, 0.0, 1.0);
}
)";
    const char* kQuadFS = R"(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
out vec4 FragColor;
void main() { FragColor = texture(uTex, vUV); }   // premultiplied alpha
)";

    void WorldPass(const Scene& scene, const RenderContext& ctx)
    {
        bool any = false;
        for (auto& l : scene.UI().layers) if (l->IsWorld() && l->visible && g_targets.count(l->id)) { any = true; break; }
        if (!any) return;
        if (!g_shader) {
            g_shader = std::make_unique<Shader>();
            if (!g_shader->LoadFromSource(kQuadVS, kQuadFS, "World UI")) return;
            const float quad[12] = { 0,0, 1,0, 1,1,  0,0, 1,1, 0,1 };
            glGenVertexArrays(1, &g_vao);
            glGenBuffers(1, &g_vbo);
            glBindVertexArray(g_vao);
            glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
            glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
            glBindVertexArray(0);
        }
        if (!g_shader->IsValid()) return;
        g_shader->Bind();
        g_shader->SetInt("uTex", 0);
        glBindVertexArray(g_vao);
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        mat4 viewProj = ctx.view.projection * ctx.view.view;
        for (auto& l : scene.UI().layers) {
            if (!l->IsWorld() || !l->visible) continue;
            auto it = g_targets.find(l->id);
            if (it == g_targets.end()) continue;
            if (l->drawOnTop) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST);
            g_shader->SetMat4("uMVP", viewProj * l->CanvasToWorld(scene, ctx.view.cameraPosition));
            g_shader->SetVec2("uCanvas", l->canvasSize);
            glBindTexture(GL_TEXTURE_2D, it->second.fb->ColorTexture());
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
        glBindVertexArray(0);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
    }
}

void Init() { SceneRenderer::SetWorldUIPass(&WorldPass); }

void Shutdown()
{
    SceneRenderer::SetWorldUIPass(nullptr);
    g_targets.clear();
    g_list.reset();
    g_shader.reset();
    if (g_vbo) glDeleteBuffers(1, &g_vbo);
    if (g_vao) glDeleteVertexArrays(1, &g_vao);
    g_vbo = g_vao = 0;
}

// Draws into an off-screen image with ImGui's renderer (draw: fills the list in fb pixels)
template<class Fn>
static void RenderListInto(Framebuffer& fb, bool clear, Fn draw)
{
    if (!g_list) g_list = std::make_unique<ImDrawList>(ImGui::GetDrawListSharedData());
    int w = fb.Width(), h = fb.Height();
    ImDrawList* dl = g_list.get();
    dl->_ResetForNewFrame();                     // same setup ImGui does for its own windows
    dl->_SetPixelDensity(1.0f);                  // a fresh list starts at 0 = no smooth edges
    dl->PushTexture(ImGui::GetIO().Fonts->TexRef);
    dl->PushClipRect(ImVec2(0, 0), ImVec2((float)w, (float)h));
    draw(dl);

    ImDrawData data;
    data.Valid = true;
    data.DisplayPos = ImVec2(0, 0);
    data.DisplaySize = ImVec2((float)w, (float)h);
    data.FramebufferScale = ImVec2(1, 1);
    // ImGui only refreshes GetPlatformIO().Textures at the END of a frame. We draw in the
    // middle of one: if drawing text at a new size just made the font texture grow, the new
    // texture isn't in that list yet and would never get uploaded (assert in GetTexID).
    // So hand the renderer the font atlas's live texture list instead.
    static ImVector<ImTextureData*> s_textures;
    s_textures.resize(0);
    for (ImTextureData* tex : ImGui::GetIO().Fonts->TexList)
        s_textures.push_back(tex);
    data.Textures = &s_textures;
    data.AddDrawList(dl);

    GLint prevFbo = 0, prevViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    fb.Bind();
    glViewport(0, 0, w, h);
    if (clear) {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    if (data.CmdLists.Size > 0) ImGui_ImplOpenGL3_RenderDrawData(&data);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
}

void UpdateWorldTextures(Scene& scene)
{
    // forget this scene's textures of layers that are gone (or became screen layers)
    for (auto it = g_targets.begin(); it != g_targets.end();) {
        if (it->second.scene != &scene) { ++it; continue; }
        UILayer* l = scene.UI().FindLayer(it->first);
        if (!l || !l->IsWorld()) it = g_targets.erase(it); else ++it;
    }
    for (auto& lp : scene.UI().layers) {
        UILayer& l = *lp;
        if (!l.IsWorld() || !l.visible) continue;
        l.Layout(l.canvasSize);
        float q = std::clamp(l.textureQuality, 0.25f, 4.0f);
        int w = std::clamp((int)std::lround(l.canvasSize.x * q), 1, 4096);
        int h = std::clamp((int)std::lround(l.canvasSize.y * q), 1, 4096);
        Target& t = g_targets[l.id];
        t.scene = &scene;
        if (!t.fb) t.fb = std::make_unique<Framebuffer>();
        t.fb->Resize(w, h);
        float scale = (float)w / l.canvasSize.x;
        RenderListInto(*t.fb, true, [&](ImDrawList* dl) { DrawLayer(dl, l, ImVec2(0, 0), scale); });
    }
}

void ForgetScene(const Scene* scene)
{
    for (auto it = g_targets.begin(); it != g_targets.end();)
        if (it->second.scene == scene) it = g_targets.erase(it); else ++it;
}

void RenderScreenLayersInto(Framebuffer& fb, Scene& scene)
{
    vec2 view((float)fb.Width(), (float)fb.Height());
    std::vector<UILayer*> layers;
    for (UILayer* l : scene.UI().ScreenLayersInDrawOrder()) if (l->visible) layers.push_back(l);
    if (layers.empty() || view.x < 1 || view.y < 1) return;
    RenderListInto(fb, false, [&](ImDrawList* dl) {
        for (UILayer* l : layers) {
            float s = l->ScreenScale(view);
            l->Layout(view / s);
            DrawLayer(dl, *l, ImVec2(0, 0), s);
        }
    });
}

void DrawWorldLayerGizmos(const Scene& scene, const UILayer* selected, const vec3& cameraPos)
{
    for (auto& l : scene.UI().layers) {
        if (!l->IsWorld() || !l->visible) continue;
        bool sel = l.get() == selected;
        mat4 m = l->CanvasToWorld(scene, cameraPos);
        vec2 c = l->canvasSize;
        vec3 p[4] = { vec3(m * vec4(0, 0, 0, 1)), vec3(m * vec4(c.x, 0, 0, 1)), vec3(m * vec4(c.x, c.y, 0, 1)), vec3(m * vec4(0, c.y, 0, 1)) };
        vec4 col = sel ? vec4(1.0f, 0.6f, 0.15f, 1.0f) : vec4(0.6f, 0.8f, 1.0f, 0.35f);
        for (int i = 0; i < 4; ++i) DebugDraw::Line(p[i], p[(i + 1) % 4], col);
    }
}

} // namespace UIRender
} // namespace BE
