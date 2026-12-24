// =============================================================================
//  QualityLevels.h  -  the graphics quality points (-2 .. 10) and what each one turns on.
//
//  Header-only and engine-free: the game launcher (Tools/GameLauncher) includes it too, so the launcher
//  and the game always agree on what a number of points means.
//
//  Points come from the hardware (Platform/Hardware.h: Score) the first time a launcher-built game runs,
//  or from Project Settings > Quality for games built without a launcher. They are written to the game's
//  Settings.json (in its save folder); players and scripts can change any value there afterwards.
//
//  Quality only ever turns things DOWN: an effect the scene doesn't use stays off at 10 points, and a
//  scene's own Shadow Resolution is the most it gets.
// =============================================================================
#pragma once
#include <cstdio>
#include <string>

namespace BE {

struct QualityLevel {
    int   points = 10;
    float renderScale = 1.0f;          // the game draws at this fraction of the window size (0.5 .. 1)
    bool  shadows = true;
    int   shadowResolution = 2;        // the most allowed: 0 = 1024, 1 = 2048, 2 = 4096
    float shadowDistance = 1.0f;       // times the scene's shadow distance
    bool  postProcessing = true;       // off: no post effects at all
    bool  bloom = true, ambientOcclusion = true, depthOfField = true, motionBlur = true, fxaa = true;
    bool  anisotropic = true;          // sharper textures at shallow angles (applies at the next start)
    bool  vsync = true;                // "Triple Buffering" (Settings.json from before says "VSync")
    int   frameRateLimit = 0;          // 0 = no limit, else at least 20
};

inline int ClampPoints(int p) { return p < -2 ? -2 : (p > 10 ? 10 : p); }

// What each number of points turns on.
//   -2  very weak (software drawing, old laptops): half resolution, nothing extra, 30 fps
//    0  weak integrated graphics: 70 % resolution, no shadows, no effects
//    3  most integrated graphics / old cards: full resolution, small shadows, anti-aliasing, bloom
//    6  a mid-range graphics card: everything, 2048 shadows
//   10  the best: everything, sharpest and longest shadows, no frame limit
inline QualityLevel QualityForPoints(int points)
{
    QualityLevel q;
    int p = ClampPoints(points);
    q.points = p;
    static const float scale[13] = { 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    q.renderScale     = scale[p + 2];
    q.shadows         = p >= 1;
    q.shadowResolution= p >= 8 ? 2 : (p >= 4 ? 1 : 0);
    q.shadowDistance  = p >= 10 ? 1.5f : (p >= 9 ? 1.25f : (p >= 3 ? 1.0f : 0.6f));
    q.postProcessing  = p >= 1;
    q.fxaa            = p >= 1;
    q.bloom           = p >= 2;
    q.motionBlur      = p >= 4;
    q.depthOfField    = p >= 5;
    q.ambientOcclusion= p >= 6;
    q.anisotropic     = p >= 2;
    q.vsync           = true;
    q.frameRateLimit  = p <= -1 ? 30 : (p == 0 ? 60 : 0);
    return q;
}

inline const char* QualityPointsName(int points)
{
    switch (ClampPoints(points)) {
        case -2: return "Lowest";
        case -1: case 0: return "Very low";
        case 1: case 2: return "Low";
        case 3: case 4: return "Medium";
        case 5: case 6: return "High";
        case 7: case 8: return "Very high";
        default: return "Best";
    }
}

// Settings.json as the launcher writes it the first time (the game reads it with a JSON parser, so the
// launcher - which has no JSON library - writes this fixed layout). Keys match Quality.cpp.
inline std::string QualityToJson(const QualityLevel& q, const std::string& detected)
{
    auto b = [](bool v) { return std::string(v ? "true" : "false"); };
    auto f = [](float v) { char s[32]; std::snprintf(s, sizeof(s), "%.2f", v); return std::string(s); };
    std::string j = "{\n";
    j += "  \"Points\": " + std::to_string(q.points) + ",\n";
    if (!detected.empty()) j += "  \"Detected\": \"" + detected + "\",\n";
    j += "  \"Render Scale\": " + f(q.renderScale) + ",\n";
    j += "  \"Shadows\": " + b(q.shadows) + ",\n";
    j += "  \"Shadow Resolution\": " + std::to_string(q.shadowResolution) + ",\n";
    j += "  \"Shadow Distance\": " + f(q.shadowDistance) + ",\n";
    j += "  \"Post Processing\": " + b(q.postProcessing) + ",\n";
    j += "  \"Anti-aliasing\": " + b(q.fxaa) + ",\n";
    j += "  \"Bloom\": " + b(q.bloom) + ",\n";
    j += "  \"Motion Blur\": " + b(q.motionBlur) + ",\n";
    j += "  \"Depth of Field\": " + b(q.depthOfField) + ",\n";
    j += "  \"Ambient Occlusion\": " + b(q.ambientOcclusion) + ",\n";
    j += "  \"Anisotropic Filtering\": " + b(q.anisotropic) + ",\n";
    j += "  \"Triple Buffering\": " + b(q.vsync) + ",\n";
    j += "  \"FPS Limit\": " + std::to_string(q.frameRateLimit) + "\n";
    j += "}\n";
    return j;
}

} // namespace BE
