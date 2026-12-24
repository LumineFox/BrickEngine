// =============================================================================
//  SceneSettings.h  (Plugin)  -  the look of the whole scene.
//  Edit it in the "Scene Settings" tab next to the Inspector.
//
//    Sky       a sky shader (Shaders/Skybox.glsl) + its colors / textures,
//              or a plain background color
//    Ambient   light that comes from everywhere: one color, a sky/horizon/
//              ground gradient, or BAKED from the sky
//    Fog       linear or exponential, any color
//    Baked     bake the sky into the ambient light (button or automatically),
//              intensities, shadow map resolution
//    Post Processing   "Use Post Processing" + bloom, depth of field, color grading,
//              vignette, AO, outline ... (see PostProcessing.h)
//
//  One per scene. It lives on a hidden brick called "Scene Settings".
//  From scripts:  Scenes::SetFog(true, {0.7, 0.75, 0.8}, 0.03f);
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"
#include "Rendering/PostProcessing.h"
#include <map>
#include <string>

namespace BE {

class Shader;

class SceneSettings : public Component, public IEnvironmentSource {
    BRICK_COMPONENT(SceneSettings)
public:
    enum SkyMode     { Skybox = 0, SolidColor = 1 };
    enum AmbientMode { Flat = 0, Gradient = 1, BakedFromSky = 2 };
    enum FogMode     { FogOff = 0, FogLinear = 1, FogExponential = 2 };

    // ---- Sky ----
    int  skyMode = Skybox;
    std::string skyShader = "Shaders/Skybox.glsl";
    std::map<std::string, vec4>        skyValues;     // the sky shader's uniforms
    std::map<std::string, std::string> skyTextures;
    vec4 backgroundColor { 0.19f, 0.30f, 0.47f, 1.0f };   // SolidColor mode

    // ---- Ambient ----
    int   ambientMode = BakedFromSky;
    vec3  ambientColor { 0.22f, 0.24f, 0.28f };       // Flat (and the horizon for Gradient)
    vec3  ambientSkyColor { 0.30f, 0.38f, 0.50f };    // Gradient: from above
    vec3  ambientGroundColor { 0.16f, 0.15f, 0.14f }; // Gradient: from below
    float ambientIntensity = 1.0f;

    // ---- Fog ----
    int   fogMode = FogOff;
    vec3  fogColor { 0.62f, 0.68f, 0.76f };
    float fogStart = 15.0f, fogEnd = 90.0f;   // linear
    float fogDensity = 0.02f;                 // exponential
    bool  fogMatchesHorizon = true;           // fog takes the baked horizon color

    // ---- Baked ----
    bool  autoBake = true;                    // re-bake when the sky changes
    vec3  bakedSky { 0.3f }, bakedHorizon { 0.25f }, bakedGround { 0.15f };   // results (saved)
    int   shadowResolution = 1;               // 0 = 1024, 1 = 2048, 2 = 4096

    // ---- Post Processing ----
    PostProcessing post;

    void RequestBake() { m_bakeRequested = true; }
    Shader* GetSkyShader() const;

    // Component
    void Reflect(Reflector& r) override;
    void OnValidate() override { if (autoBake) m_bakeRequested = true; }

    // IEnvironmentSource
    void ApplyEnvironment(LightEnvironment& env) override;
    bool HasSky() const override { return skyMode == Skybox; }
    vec4 BackgroundColor() const override { return backgroundColor; }
    void RenderSky(const SkyContext& ctx) override;
    bool WantsBake() const override { return m_bakeRequested && skyMode == Skybox; }
    void OnBaked(const vec3& sky, const vec3& equator, const vec3& ground) override;
    bool WantsPostProcess() const override { return post.enabled; }
    bool RenderPostProcess(const PostProcessContext& ctx, PostTarget& result) override { return post.Render(ctx, result); }

private:
    bool m_bakeRequested = true;              // bake once after loading
};

} // namespace BE
