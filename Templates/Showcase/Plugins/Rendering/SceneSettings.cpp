#include "Rendering/SceneSettings.h"
#include "Rendering/Material.h"
#include "Graphics/Assets.h"
#include "Core/Log.h"
#include <cstdio>
#include <algorithm>

namespace BE {

Shader* SceneSettings::GetSkyShader() const { return Assets::GetShader(skyShader); }

void SceneSettings::Reflect(Reflector& r)
{
    bool all = r.IsLoading() || r.IsSaving();

    r.Header("Sky");
    r.Enum("Sky", skyMode, { "Skybox shader", "Solid color" });
    if (skyMode == Skybox || all) {
        r.Asset("Sky Shader", skyShader, ".glsl");
        if (r.IsLoading()) { r.Properties("Sky Values", skyValues, {}); r.Textures("Sky Textures", skyTextures, {}); }
        else {
            Shader* s = GetSkyShader();
            r.Properties("Sky Values", skyValues, s->Properties());
            r.Textures("Sky Textures", skyTextures, s->Properties());
        }
    }
    if (skyMode == SolidColor || all) r.Field("Background", backgroundColor, AsColor());

    r.Header("Ambient Light");
    r.Enum("Source", ambientMode, { "Flat color", "Gradient (sky / horizon / ground)", "Baked from the sky" });
    // (field names are also the keys in the scene file, so they never change with the mode)
    if (ambientMode == Flat || ambientMode == Gradient || all)
        r.Field("Ambient Color", ambientColor, FieldOptions{ 0, 0, 0.05f, true, false, "Flat: the color. Gradient: the horizon." });
    if (ambientMode == Gradient || all) {
        r.Field("Sky Light", ambientSkyColor, AsColor());
        r.Field("Ground Light", ambientGroundColor, AsColor());
    }
    r.Field("Intensity", ambientIntensity, Range(0.0f, 3.0f));

    r.Header("Fog");
    r.Enum("Fog", fogMode, { "Off", "Linear (start to end)", "Exponential (density)" });
    if (fogMode != FogOff || all) {
        r.Field("Match Horizon", fogMatchesHorizon, Tooltip("Use the baked horizon color so fog blends into the sky"));
        if (!fogMatchesHorizon || all) r.Field("Fog Color", fogColor, AsColor());
        if (fogMode == FogLinear || all) { r.Field("Start", fogStart); r.Field("End", fogEnd); }
        if (fogMode == FogExponential || all) r.Field("Density", fogDensity, Range(0.0f, 0.2f));
    }

    r.Header("Baked");
    r.Field("Auto Bake", autoBake, Tooltip("Bake the sky into the ambient light whenever a sky setting changes"));
    if (r.Button("Bake Environment Lighting Now")) RequestBake();
    r.Field("Baked Sky", bakedSky, FieldOptions{ 0, 0, 0.05f, true, true });
    r.Field("Baked Horizon", bakedHorizon, FieldOptions{ 0, 0, 0.05f, true, true });
    r.Field("Baked Ground", bakedGround, FieldOptions{ 0, 0, 0.05f, true, true });
    r.Enum("Shadow Resolution", shadowResolution, { "1024 (fast)", "2048", "4096 (sharp)" });
    if (!all) r.Info("Baking samples the sky in every direction and stores 3 ambient colors in the scene, "
                     "so lighting matches the sky without any cost while playing.");

    r.Header("Post Processing");
    post.Reflect(r);
}

void SceneSettings::ApplyEnvironment(LightEnvironment& env)
{
    float k = ambientIntensity;
    switch (ambientMode) {
        case Flat:
            env.ambient = env.ambientSky = env.ambientGround = ambientColor * k;
            break;
        case Gradient:
            env.ambient = ambientColor * k; env.ambientSky = ambientSkyColor * k; env.ambientGround = ambientGroundColor * k;
            break;
        default:   // baked
            env.ambient = bakedHorizon * k; env.ambientSky = bakedSky * k; env.ambientGround = bakedGround * k;
            break;
    }
    env.fogMode = fogMode;
    vec3 horizon = skyMode == Skybox ? bakedHorizon : vec3(backgroundColor);
    env.fogColor = (fogMatchesHorizon ? horizon : fogColor);
    env.fogStart = fogStart;
    env.fogEnd = std::max(fogEnd, fogStart + 0.01f);
    env.fogDensity = fogDensity;
    static const int sizes[3] = { 1024, 2048, 4096 };
    env.shadowMapSize = sizes[std::max(0, std::min(2, shadowResolution))];
}

void SceneSettings::RenderSky(const SkyContext& ctx)
{
    Shader* shader = GetSkyShader();
    shader->Bind();
    ApplySkyUniforms(shader, ctx);
    Material::ApplyValues(shader, &skyValues, &skyTextures, Material::Opaque);
    DrawFullscreenTriangle();
}

void SceneSettings::OnBaked(const vec3& sky, const vec3& equator, const vec3& ground)
{
    bakedSky = sky;
    bakedHorizon = equator;
    bakedGround = ground;
    m_bakeRequested = false;
}

REGISTER_COMPONENT(SceneSettings, "Rendering/Scene Settings")

} // namespace BE
