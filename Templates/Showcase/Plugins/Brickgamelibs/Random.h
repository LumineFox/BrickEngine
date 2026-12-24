// Random.h (Brickgamelibs) - random numbers, like Unity's Random.
#pragma once
#include "Core/Math.h"

namespace BE {

struct Random {
    static float Range(float min, float max);   // min..max
    static int   Range(int min, int maxExclusive); // min..max-1  (Range(1, 7) = dice)
    static float Value();                        // 0..1
    static bool  Chance(float probability);      // Chance(0.25f) = true 25% of the time
    static vec3  InsideUnitSphere();
    static vec3  OnUnitSphere();
    static vec2  InsideUnitCircle();
    static vec4  Color(float saturation = 0.8f, float brightness = 0.95f);   // a random bright color
    static void  Seed(unsigned int seed);        // same seed = same sequence (replays, tests)
};

} // namespace BE
