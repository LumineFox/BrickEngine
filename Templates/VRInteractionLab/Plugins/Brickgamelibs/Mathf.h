// Mathf.h (Brickgamelibs) - small math helpers, named like Unity's Mathf.
#pragma once
#include "Core/Math.h"
#include <algorithm>
#include <cmath>

namespace BE {

struct Mathf {
    static constexpr float PI = 3.14159265358979f;
    static constexpr float Deg2Rad = PI / 180.0f;
    static constexpr float Rad2Deg = 180.0f / PI;

    static float Clamp(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
    static float Clamp01(float v)                   { return Clamp(v, 0.0f, 1.0f); }
    static float Lerp(float a, float b, float t)    { return a + (b - a) * Clamp01(t); }
    static vec3  Lerp(const vec3& a, const vec3& b, float t) { return a + (b - a) * Clamp01(t); }
    static float InverseLerp(float a, float b, float v) { return a == b ? 0.0f : Clamp01((v - a) / (b - a)); }
    // Maps v from range [inMin,inMax] to [outMin,outMax]
    static float Remap(float v, float inMin, float inMax, float outMin, float outMax) {
        return outMin + (outMax - outMin) * ((v - inMin) / (inMax - inMin));
    }
    static bool  Approximately(float a, float b)    { return std::fabs(a - b) < 1e-5f * std::max(1.0f, std::max(std::fabs(a), std::fabs(b))); }

    // Moves current towards target by at most maxDelta (never overshoots)
    static float MoveTowards(float current, float target, float maxDelta) {
        if (std::fabs(target - current) <= maxDelta) return target;
        return current + (target > current ? maxDelta : -maxDelta);
    }
    static vec3 MoveTowards(const vec3& current, const vec3& target, float maxDelta) {
        vec3 d = target - current;
        float dist = glm::length(d);
        return (dist <= maxDelta || dist == 0.0f) ? target : current + d / dist * maxDelta;
    }

    // Smoothly follows a target (great for cameras). Keep 'velocity' as a member.
    static vec3 SmoothDamp(const vec3& current, const vec3& target, vec3& velocity, float smoothTime, float dt) {
        smoothTime = std::max(0.0001f, smoothTime);
        float omega = 2.0f / smoothTime, x = omega * dt;
        float exp = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
        vec3 change = current - target;
        vec3 temp = (velocity + omega * change) * dt;
        velocity = (velocity - omega * temp) * exp;
        return target + (change + temp) * exp;
    }

    static float Repeat(float t, float length)   { return t - std::floor(t / length) * length; }
    static float PingPong(float t, float length) { t = Repeat(t, length * 2.0f); return length - std::fabs(t - length); }
    static float Sign(float v)                   { return v >= 0.0f ? 1.0f : -1.0f; }
};

} // namespace BE
