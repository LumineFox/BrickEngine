// Light.h (Plugin) - a directional (sun), point, or spot light.
//   Spot = a cone of light shining along the brick's Forward (-Z): rotate the brick to aim it.
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"

namespace BE {

class Light : public Component, public ILightSource, public IGizmoSource {
    BRICK_COMPONENT(Light)
public:
    enum LightType { Directional = 0, Point = 1, Spot = 2 };
    int   type = Directional;
    vec3  color { 1.0f, 0.96f, 0.9f };
    float intensity = 1.0f;
    float range = 10.0f;       // point + spot lights
    float spotAngle = 45.0f;   // spot: how wide the cone is (degrees, edge to edge)
    float spotSoftness = 0.3f; // spot: 0 = hard edge, 1 = fades all the way from the center
    // Shadows (directional lights)
    bool  castShadows = true;
    float shadowStrength = 0.85f;
    float shadowDistance = 30.0f;
    float shadowSoftness = 1.5f;

    void Reflect(Reflector& r) override {
        bool all = r.IsLoading() || r.IsSaving();
        r.Enum("Type", type, { "Directional", "Point", "Spot" });
        r.Field("Color", color, AsColor());
        r.Field("Intensity", intensity, Range(0.0f, 8.0f));
        if (type == Point || type == Spot || all) r.Field("Range", range);
        if (type == Spot || all) {
            r.Field("Spot Angle", spotAngle, Range(1.0f, 179.0f));
            r.Field("Spot Softness", spotSoftness, Range(0.0f, 1.0f));
        }
        if (type == Directional || all) {
            r.Field("Cast Shadows", castShadows);
            r.Field("Shadow Strength", shadowStrength, Range(0.0f, 1.0f));
            r.Field("Shadow Distance", shadowDistance, Tooltip("How far from the camera shadows are drawn. Smaller = sharper."));
            r.Field("Shadow Softness", shadowSoftness, Range(0.0f, 4.0f));
        }
    }

    void AddToLighting(LightEnvironment& env) override;
    void DrawGizmos(bool selected) override;
};

} // namespace BE
