// =============================================================================
//  PostProcessing.h  (Plugin)  -  effects applied to the finished picture.
//  Part of Scene Settings: tick "Use Post Processing" in the Scene Settings tab,
//  then switch on the effects you want.
//
//    Ambient Occlusion   soft contact shadows in corners and creases
//    Depth of Field      blur what's nearer / farther than the focus distance
//    Motion Blur         blur when the camera moves or turns
//    Bloom               bright parts glow
//    Color Grading       exposure, contrast, saturation, hue, white balance, tint, looks
//    Split Toning        color the shadows and the highlights
//    Lens                chromatic aberration (colored fringes) + lens distortion
//    Vignette            darker (or colored) corners
//    Outline             lines around objects (from depth)
//    Pixelate / Posterize / Scanlines   retro styles
//    Sharpen, Film Grain, Anti-aliasing (FXAA)
//
//  The shaders are normal files in Shaders/PostProcessing/ - open, change and
//  save them like any shader (they reload instantly).
//  From scripts: Scenes::SetPostProcessing(true), Scenes::SetBloom(true, 0.8f) ...
// =============================================================================
#pragma once
#include "Core/Reflect.h"
#include "Rendering/RenderHooks.h"

namespace BE {

class Shader;

struct PostProcessing {
    bool  enabled = false;                    // "Use Post Processing"

    bool  ambientOcclusion = false;
    float aoIntensity = 1.0f, aoRadius = 0.6f;

    bool  depthOfField = false;
    float dofFocusDistance = 8.0f, dofFocusRange = 4.0f, dofMaxBlur = 8.0f;   // meters, meters, pixels

    bool  motionBlur = false;
    float motionBlurStrength = 0.5f;

    bool  bloom = false;
    float bloomThreshold = 0.85f, bloomIntensity = 1.0f;
    int   bloomRadius = 5;                    // 1..8 (how far the glow spreads)
    vec3  bloomTint { 1.0f };

    bool  colorGrading = false;
    float exposure = 0.0f;                    // stops (+1 = twice as bright)
    float contrast = 0.0f, saturation = 0.0f, brightness = 0.0f;   // -1..1
    float hueShift = 0.0f;                    // degrees
    float temperature = 0.0f, tint = 0.0f;    // white balance: blue..orange, green..magenta
    vec3  colorFilter { 1.0f };
    int   look = 0;                           // 0 None, 1 Black & White, 2 Sepia, 3 Invert, 4 Night Vision, 5 Warm, 6 Cold, 7 Faded Film

    bool  splitToning = false;
    vec3  splitShadows { 0.30f, 0.45f, 0.70f }, splitHighlights { 1.0f, 0.80f, 0.55f };
    float splitBalance = 0.0f, splitStrength = 0.4f;

    bool  chromaticAberration = false;
    float chromaticIntensity = 0.5f;
    bool  lensDistortion = false;
    float lensDistortionAmount = 0.25f;       // + barrel (fisheye), - pincushion

    bool  vignette = false;
    float vignetteIntensity = 0.35f, vignetteSmoothness = 0.5f, vignetteRoundness = 1.0f;
    vec3  vignetteColor { 0.0f };

    bool  outline = false;
    float outlineThickness = 1.0f, outlineThreshold = 0.25f;
    vec4  outlineColor { 0.0f, 0.0f, 0.0f, 1.0f };

    bool  pixelate = false;
    int   pixelSize = 4;
    bool  posterize = false;
    int   posterizeLevels = 8;
    bool  scanlines = false;
    float scanlineIntensity = 0.3f, scanlineSize = 2.0f;   // pixels per line

    bool  sharpen = false;
    float sharpenAmount = 0.4f;
    bool  filmGrain = false;
    float grainIntensity = 0.15f, grainSize = 1.5f;
    bool  fxaa = true;                        // anti-aliasing: smooths jagged edges

    void Reflect(Reflector& r);
    bool Render(const PostProcessContext& ctx, PostTarget& result);
};

} // namespace BE
