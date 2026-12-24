// PostProcessing.cpp - see PostProcessing.h. Each effect is a fullscreen pass with a
// shader from Shaders/PostProcessing/; the picture goes from one temporary image to the next.
#include "Rendering/PostProcessing.h"
#include "Project/Quality.h"
#include "Graphics/Assets.h"
#include "Graphics/Shader.h"
#include <algorithm>
#include <vector>

namespace BE {

void PostProcessing::Reflect(Reflector& r)
{
    bool all = r.IsLoading() || r.IsSaving();   // inspector shows only what's switched on
    r.Field("Use Post Processing", enabled);
    if (!enabled && !all) { r.Info("Tick 'Use Post Processing' to add effects to the picture (Game view, Scene view, stream cameras)."); return; }

    r.Header("Anti-aliasing & Sharpen");
    r.Field("Anti-aliasing (FXAA)", fxaa, Tooltip("Smooths jagged edges"));
    r.Field("Sharpen", sharpen);
    if (sharpen || all) r.Field("Sharpen Amount", sharpenAmount, Range(0.0f, 2.0f));

    r.Header("Ambient Occlusion");
    r.Field("Ambient Occlusion", ambientOcclusion, Tooltip("Soft shadows where things meet: corners, creases, objects on the ground"));
    if (ambientOcclusion || all) {
        r.Field("AO Intensity", aoIntensity, Range(0.0f, 4.0f));
        r.Field("AO Radius", aoRadius, Range(0.05f, 3.0f));
    }

    r.Header("Depth of Field");
    r.Field("Depth of Field", depthOfField, Tooltip("Blurs what's nearer or farther than the focus distance (like a camera lens)"));
    if (depthOfField || all) {
        r.Field("Focus Distance", dofFocusDistance, Range(0.1f, 100.0f));
        r.Field("Focus Range", dofFocusRange, FieldOptions{ 0.0f, 50.0f, 0.05f, false, false, "How deep the sharp area is (meters)" });
        r.Field("Max Blur", dofMaxBlur, FieldOptions{ 1.0f, 24.0f, 0.05f, false, false, "Blur size in pixels" });
    }

    r.Header("Motion Blur");
    r.Field("Motion Blur", motionBlur, Tooltip("Blurs the picture when the camera moves or turns"));
    if (motionBlur || all) r.Field("Motion Blur Strength", motionBlurStrength, Range(0.0f, 2.0f));

    r.Header("Bloom");
    r.Field("Bloom", bloom, Tooltip("Bright parts of the picture glow"));
    if (bloom || all) {
        r.Field("Bloom Threshold", bloomThreshold, FieldOptions{ 0.0f, 1.0f, 0.05f, false, false, "How bright a pixel must be to glow" });
        r.Field("Bloom Intensity", bloomIntensity, Range(0.0f, 4.0f));
        r.Field("Bloom Radius", bloomRadius, Range(1.0f, 8.0f));
        r.Field("Bloom Tint", bloomTint, AsColor());
    }

    r.Header("Color Grading");
    r.Field("Color Grading", colorGrading);
    if (colorGrading || all) {
        r.Field("Exposure", exposure, FieldOptions{ -4.0f, 4.0f, 0.05f, false, false, "In stops: +1 = twice as bright" });
        r.Field("Contrast", contrast, Range(-1.0f, 1.0f));
        r.Field("Saturation", saturation, Range(-1.0f, 1.0f));
        r.Field("Brightness", brightness, Range(-1.0f, 1.0f));
        r.Field("Hue Shift", hueShift, Range(-180.0f, 180.0f));
        r.Field("Temperature", temperature, FieldOptions{ -1.0f, 1.0f, 0.05f, false, false, "White balance: - cooler (blue), + warmer (orange)" });
        r.Field("Tint", tint, FieldOptions{ -1.0f, 1.0f, 0.05f, false, false, "White balance: - green, + magenta" });
        r.Field("Color Filter", colorFilter, AsColor());
        r.Enum("Look", look, { "None", "Black & White", "Sepia", "Invert", "Night Vision", "Warm", "Cold", "Faded Film" });
    }

    r.Header("Split Toning");
    r.Field("Split Toning", splitToning, Tooltip("Colors the dark and the bright parts differently (film look)"));
    if (splitToning || all) {
        r.Field("Shadows Color", splitShadows, AsColor());
        r.Field("Highlights Color", splitHighlights, AsColor());
        r.Field("Split Balance", splitBalance, Range(-1.0f, 1.0f));
        r.Field("Split Strength", splitStrength, Range(0.0f, 1.0f));
    }

    r.Header("Lens");
    r.Field("Chromatic Aberration", chromaticAberration, Tooltip("Red / blue fringes towards the edges, like a cheap lens"));
    if (chromaticAberration || all) r.Field("Aberration Intensity", chromaticIntensity, Range(0.0f, 2.0f));
    r.Field("Lens Distortion", lensDistortion);
    if (lensDistortion || all) r.Field("Distortion Amount", lensDistortionAmount, FieldOptions{ -1.0f, 1.0f, 0.05f, false, false, "+ fisheye (barrel), - pincushion" });

    r.Header("Vignette");
    r.Field("Vignette", vignette, Tooltip("Darker (or colored) corners"));
    if (vignette || all) {
        r.Field("Vignette Intensity", vignetteIntensity, Range(0.0f, 1.0f));
        r.Field("Vignette Smoothness", vignetteSmoothness, Range(0.01f, 1.0f));
        r.Field("Vignette Roundness", vignetteRoundness, FieldOptions{ 0.0f, 1.0f, 0.05f, false, false, "1 = a circle, 0 = follows the screen shape" });
        r.Field("Vignette Color", vignetteColor, AsColor());
    }

    r.Header("Outline");
    r.Field("Outline", outline, Tooltip("Lines around objects, found from the depth (cartoon look - try it with the Toon shader)"));
    if (outline || all) {
        r.Field("Outline Thickness", outlineThickness, Range(0.5f, 4.0f));
        r.Field("Outline Threshold", outlineThreshold, FieldOptions{ 0.01f, 1.0f, 0.05f, false, false, "Lower = more lines" });
        r.Field("Outline Color", outlineColor, AsColor());
    }

    r.Header("Retro");
    r.Field("Pixelate", pixelate);
    if (pixelate || all) r.Field("Pixel Size", pixelSize, Range(2.0f, 32.0f));
    r.Field("Posterize", posterize, Tooltip("Fewer colors (banding)"));
    if (posterize || all) r.Field("Posterize Levels", posterizeLevels, Range(2.0f, 32.0f));
    r.Field("Scanlines", scanlines, Tooltip("Old TV / CRT lines"));
    if (scanlines || all) {
        r.Field("Scanline Intensity", scanlineIntensity, Range(0.0f, 1.0f));
        r.Field("Scanline Size", scanlineSize, Range(1.0f, 8.0f));
    }
    r.Field("Film Grain", filmGrain);
    if (filmGrain || all) {
        r.Field("Grain Intensity", grainIntensity, Range(0.0f, 1.0f));
        r.Field("Grain Size", grainSize, Range(1.0f, 4.0f));
    }
}

// ================================== rendering ======================================
namespace {
struct Chain {
    const PostProcessContext& ctx;
    unsigned int source;               // the picture so far
    PostTarget   last;                 // where it lives (once a pass ran)
    bool         any = false;

    // Binds the shader + the usual inputs; the caller sets its own uniforms, then calls Draw()
    Shader* Begin(const char* path)
    {
        Shader* s = Assets::GetShader(path);
        if (!s || !s->IsValid()) return nullptr;
        s->Bind();
        mat4 invProj = mat4(glm::inverse(glm::dmat4(ctx.projection)));
        s->SetInt("pp_Source", 0);
        s->SetInt("pp_Depth", 1);
        s->SetVec2("pp_Resolution", vec2((float)ctx.width, (float)ctx.height));
        s->SetVec2("pp_TexelSize", vec2(1.0f / (float)ctx.width, 1.0f / (float)ctx.height));
        s->SetFloat("pp_Time", ctx.time);
        s->SetMat4("pp_Projection", ctx.projection);
        s->SetMat4("pp_InverseProjection", invProj);
        PostFX::BindTexture(0, source);
        PostFX::BindTexture(1, ctx.sceneDepth, false);
        return s;
    }
    // Draws into a new full-size image; it becomes the picture
    void Draw(bool hdr = false)
    {
        PostTarget dst = PostFX::Acquire(ctx.width, ctx.height, hdr);
        PostFX::Bind(dst);
        DrawFullscreenTriangle();
        source = dst.texture;
        last = dst;
        any = true;
    }
};
}

bool PostProcessing::Render(const PostProcessContext& ctx, PostTarget& result)
{
    if (!enabled || ctx.width < 2 || ctx.height < 2) return false;
    // A game's quality settings (Settings.json) can turn the costly effects off for this frame
    const QualityLevel& q = Quality::Get();
    struct Allowed {
        PostProcessing& p; bool ao, dof, mb, bloom, fxaa;
        Allowed(PostProcessing& pp, const QualityLevel& q) : p(pp), ao(pp.ambientOcclusion), dof(pp.depthOfField), mb(pp.motionBlur),
                                                            bloom(pp.bloom), fxaa(pp.fxaa) {
            p.ambientOcclusion = ao && q.ambientOcclusion; p.depthOfField = dof && q.depthOfField; p.motionBlur = mb && q.motionBlur;
            p.bloom = bloom && q.bloom; p.fxaa = fxaa && q.fxaa;
        }
        ~Allowed() { p.ambientOcclusion = ao; p.depthOfField = dof; p.motionBlur = mb; p.bloom = bloom; p.fxaa = fxaa; }
    } allowed(*this, q);
    Chain c{ ctx, ctx.sceneColor, {} };

    // ---- Ambient occlusion: compute it (pass 0), then blur it and darken the picture (pass 1) ----
    if (ambientOcclusion) {
        if (Shader* s = c.Begin("Shaders/PostProcessing/AmbientOcclusion.glsl")) {
            s->SetInt("pp_Pass", 0);
            s->SetFloat("pp_AORadius", aoRadius);
            PostTarget aoTex = PostFX::Acquire(ctx.width, ctx.height, true);   // (occlusion + each pixel's distance)
            PostFX::Bind(aoTex);
            DrawFullscreenTriangle();
            s = c.Begin("Shaders/PostProcessing/AmbientOcclusion.glsl");
            s->SetInt("pp_Pass", 1);
            s->SetInt("pp_AOTexture", 2);
            s->SetFloat("pp_AOIntensity", aoIntensity);
            PostFX::BindTexture(2, aoTex.texture);
            c.Draw();
        }
    }

    if (depthOfField)
        if (Shader* s = c.Begin("Shaders/PostProcessing/DepthOfField.glsl")) {
            s->SetFloat("pp_FocusDistance", dofFocusDistance);
            s->SetFloat("pp_FocusRange", std::max(0.01f, dofFocusRange));
            s->SetFloat("pp_MaxBlur", dofMaxBlur);
            c.Draw();
        }

    if (motionBlur)
        if (Shader* s = c.Begin("Shaders/PostProcessing/MotionBlur.glsl")) {
            s->SetMat4("pp_InverseViewProj", InverseViewProj(ctx.projection, ctx.view));
            s->SetMat4("pp_PreviousViewProj", ctx.previousViewProj);
            s->SetFloat("pp_Strength", motionBlurStrength);
            c.Draw();
        }

    // ---- Bloom: bright parts -> smaller and smaller images -> back up, blurred ----
    unsigned int bloomTexture = 0;
    int bloomLevels = 0;
    if (bloom) {
        const char* path = "Shaders/PostProcessing/Bloom.glsl";
        std::vector<PostTarget> mips;
        int w = ctx.width / 2, h = ctx.height / 2;
        unsigned int from = c.source;
        for (int i = 0; i < std::clamp(bloomRadius, 1, 8) && w >= 2 && h >= 2; ++i) {
            Shader* s = Assets::GetShader(path);
            if (!s || !s->IsValid()) break;
            s->Bind();
            s->SetInt("pp_Source", 0);
            s->SetInt("pp_Pass", i == 0 ? 0 : 1);            // 0 = keep only the bright parts
            s->SetFloat("pp_Threshold", bloomThreshold);
            vec2 srcSize = i == 0 ? vec2((float)ctx.width, (float)ctx.height) : vec2((float)mips.back().width, (float)mips.back().height);
            s->SetVec2("pp_TexelSize", 1.0f / srcSize);
            PostTarget dst = PostFX::Acquire(w, h, true);
            PostFX::Bind(dst);
            PostFX::BindTexture(0, from);
            DrawFullscreenTriangle();
            mips.push_back(dst);
            from = dst.texture;
            w /= 2; h /= 2;
        }
        // back up: each level = blurred smaller level + this level
        for (int i = (int)mips.size() - 2; i >= 0; --i) {
            Shader* s = Assets::GetShader(path);
            s->Bind();
            s->SetInt("pp_Source", 0);
            s->SetInt("pp_Higher", 1);
            s->SetInt("pp_Pass", 2);
            s->SetVec2("pp_TexelSize", vec2(1.0f / (float)mips[(size_t)i + 1].width, 1.0f / (float)mips[(size_t)i + 1].height));
            PostTarget dst = PostFX::Acquire(mips[(size_t)i].width, mips[(size_t)i].height, true);
            PostFX::Bind(dst);
            PostFX::BindTexture(0, from);
            PostFX::BindTexture(1, mips[(size_t)i].texture);
            DrawFullscreenTriangle();
            from = dst.texture;
        }
        if (!mips.empty()) { bloomTexture = from; bloomLevels = (int)mips.size(); }
    }

    // ---- Uber: lens, bloom, outline, color grading, split toning, posterize, vignette ----
    bool uber = bloomTexture || colorGrading || splitToning || chromaticAberration || lensDistortion ||
                vignette || outline || pixelate || posterize;
    if (uber)
        if (Shader* s = c.Begin("Shaders/PostProcessing/Uber.glsl")) {
            s->SetInt("pp_Bloom", 2);
            PostFX::BindTexture(2, bloomTexture ? bloomTexture : c.source);
            // every level was added on the way up: divide so the radius doesn't change the brightness
            s->SetFloat("pp_BloomIntensity", bloomTexture ? bloomIntensity / (float)std::max(1, bloomLevels) : 0.0f);
            s->SetVec3("pp_BloomTint", bloomTint);
            s->SetFloat("pp_Aberration", chromaticAberration ? chromaticIntensity : 0.0f);
            s->SetFloat("pp_Distortion", lensDistortion ? lensDistortionAmount : 0.0f);
            s->SetFloat("pp_PixelSize", pixelate ? (float)std::max(1, pixelSize) : 0.0f);
            s->SetInt("pp_ColorGrading", colorGrading ? 1 : 0);
            s->SetFloat("pp_Exposure", exposure);
            s->SetFloat("pp_Contrast", contrast);
            s->SetFloat("pp_Saturation", saturation);
            s->SetFloat("pp_Brightness", brightness);
            s->SetFloat("pp_HueShift", hueShift);
            s->SetFloat("pp_Temperature", temperature);
            s->SetFloat("pp_Tint", tint);
            s->SetVec3("pp_ColorFilter", colorFilter);
            s->SetInt("pp_Look", look);
            s->SetFloat("pp_SplitStrength", splitToning ? splitStrength : 0.0f);
            s->SetVec3("pp_SplitShadows", splitShadows);
            s->SetVec3("pp_SplitHighlights", splitHighlights);
            s->SetFloat("pp_SplitBalance", splitBalance);
            s->SetFloat("pp_Posterize", posterize ? (float)std::max(2, posterizeLevels) : 0.0f);
            s->SetFloat("pp_Vignette", vignette ? vignetteIntensity : 0.0f);
            s->SetFloat("pp_VignetteSmoothness", vignetteSmoothness);
            s->SetFloat("pp_VignetteRoundness", vignetteRoundness);
            s->SetVec3("pp_VignetteColor", vignetteColor);
            s->SetFloat("pp_Outline", outline ? outlineThickness : 0.0f);
            s->SetFloat("pp_OutlineThreshold", outlineThreshold);
            s->SetVec4("pp_OutlineColor", outlineColor);
            c.Draw();
        }

    // ---- Finish: FXAA, sharpen, scanlines, film grain (last, so they stay crisp) ----
    if (fxaa || sharpen || scanlines || filmGrain)
        if (Shader* s = c.Begin("Shaders/PostProcessing/Finish.glsl")) {
            s->SetInt("pp_FXAA", fxaa ? 1 : 0);
            s->SetFloat("pp_Sharpen", sharpen ? sharpenAmount : 0.0f);
            s->SetFloat("pp_Scanlines", scanlines ? scanlineIntensity : 0.0f);
            s->SetFloat("pp_ScanlineSize", std::max(1.0f, scanlineSize));
            s->SetFloat("pp_Grain", filmGrain ? grainIntensity : 0.0f);
            s->SetFloat("pp_GrainSize", std::max(1.0f, grainSize));
            c.Draw();
        }

    if (!c.any) return false;
    result = c.last;
    return true;
}

} // namespace BE
