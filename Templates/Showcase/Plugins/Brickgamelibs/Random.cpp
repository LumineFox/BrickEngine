#include "Brickgamelibs/Random.h"
#include <random>
#include <cmath>

namespace BE {

static std::mt19937& Rng() { static std::mt19937 rng{ std::random_device{}() }; return rng; }

void  Random::Seed(unsigned int seed)        { Rng().seed(seed); }
float Random::Value()                        { return std::uniform_real_distribution<float>(0.0f, 1.0f)(Rng()); }
float Random::Range(float min, float max)    { return min + (max - min) * Value(); }
bool  Random::Chance(float p)                { return Value() < p; }

int Random::Range(int min, int maxExclusive)
{
    if (maxExclusive <= min) return min;
    return std::uniform_int_distribution<int>(min, maxExclusive - 1)(Rng());
}

vec3 Random::OnUnitSphere()
{
    float z = Range(-1.0f, 1.0f), a = Range(0.0f, 6.2831853f), r = std::sqrt(1.0f - z * z);
    return vec3(r * std::cos(a), r * std::sin(a), z);
}

vec3 Random::InsideUnitSphere() { return OnUnitSphere() * std::cbrt(Value()); }

vec2 Random::InsideUnitCircle()
{
    float a = Range(0.0f, 6.2831853f), r = std::sqrt(Value());
    return vec2(std::cos(a), std::sin(a)) * r;
}

vec4 Random::Color(float s, float v)
{
    // HSV -> RGB with a random hue
    float h = Value() * 6.0f;
    int i = (int)h;
    float f = h - (float)i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (i % 6) {
        case 0:  return vec4(v, t, p, 1);
        case 1:  return vec4(q, v, p, 1);
        case 2:  return vec4(p, v, t, 1);
        case 3:  return vec4(p, q, v, 1);
        case 4:  return vec4(t, p, v, 1);
        default: return vec4(v, p, q, 1);
    }
}

} // namespace BE
