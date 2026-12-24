#include "Rendering/Light.h"
#include "Graphics/DebugDraw.h"
#include "Scene/Brick.h"
#include <algorithm>
#include <cmath>

namespace BE {

void Light::AddToLighting(LightEnvironment& env)
{
    if (type == Directional) {
        if (env.haveSun) return;               // first directional light wins
        env.haveSun = true;
        env.sunDir = GetBrick()->Forward();
        env.sunColor = color * intensity;
        env.sunShadows = castShadows;
        env.shadowStrength = shadowStrength;
        env.shadowDistance = std::max(1.0f, shadowDistance);
        env.shadowSoftness = shadowSoftness;
    } else if (env.pointCount < LightEnvironment::MaxPointLights) {
        int i = env.pointCount++;
        env.pointPos[i] = GetBrick()->WorldPosition();
        env.pointColor[i] = color * intensity;
        env.pointRange[i] = range;
        env.pointDir[i] = GetBrick()->Forward();
        if (type == Spot) {
            float outer = glm::radians(std::clamp(spotAngle, 1.0f, 179.0f) * 0.5f);
            float inner = outer * (1.0f - std::clamp(spotSoftness, 0.0f, 1.0f));
            env.pointCone[i] = vec2(std::cos(outer), std::cos(inner) + 1e-4f);
        } else {
            env.pointCone[i] = vec2(-2.0f, -1.0f);   // no cone: shines everywhere
        }
    }
}

void Light::DrawGizmos(bool selected)
{
    vec3 p = GetBrick()->WorldPosition();
    vec4 c(1.0f, 0.9f, 0.3f, selected ? 1.0f : 0.6f);
    if (type == Directional) {
        DebugDraw::Sphere(p, 0.25f, c, 16);
        DebugDraw::Line(p, p + GetBrick()->Forward() * 1.5f, c);   // which way the sun shines
    } else if (type == Spot) {
        // the cone: lines from the light to a circle at the end of its range
        vec3 fwd = GetBrick()->Forward(), right = GetBrick()->Right(), up = glm::cross(right, fwd);
        float len = selected ? range : 1.0f;
        float radius = len * std::tan(glm::radians(std::clamp(spotAngle, 1.0f, 179.0f) * 0.5f));
        vec3 end = p + fwd * len;
        const int segs = 32;
        for (int k = 0; k < segs; ++k) {
            float a0 = k * 6.2831853f / segs, a1 = (k + 1) * 6.2831853f / segs;
            DebugDraw::Line(end + (right * std::cos(a0) + up * std::sin(a0)) * radius,
                            end + (right * std::cos(a1) + up * std::sin(a1)) * radius, c);
            if (k % 8 == 0) DebugDraw::Line(p, end + (right * std::cos(a0) + up * std::sin(a0)) * radius, c);
        }
        DebugDraw::Sphere(p, 0.15f, c, 12);
    } else {
        DebugDraw::Sphere(p, selected ? range : 0.25f, c, selected ? 48 : 16);
    }
}

REGISTER_COMPONENT(Light, "Rendering/Light")

} // namespace BE
