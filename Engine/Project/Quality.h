// =============================================================================
//  Quality.h  -  the game's graphics quality (Settings.json in its save folder).
//
//  A built game reads Settings.json when it starts:
//    - made by its launcher on the first start, from this computer's hardware points (-2 .. 10), or
//    - (games without a launcher) made from Project Settings > Quality > Default Points.
//  The renderer asks Quality::Get() for render scale, shadows and post effects; triple buffering, FPS limit and
//  anisotropic filtering are applied when the game starts. In the editor nothing is limited.
//
//  Scripts:  Quality::Points(), Quality::SetPoints(3), Quality::Set("Bloom", false), Quality::Save()
//  Lua:      Quality.Points(), Quality.SetPoints(3), Quality.Get("Bloom"), Quality.Set("Bloom", false), Quality.Save()
// =============================================================================
#pragma once
#include "Project/QualityLevels.h"
#include <string>
#include <vector>

namespace BE {
namespace Quality {

const QualityLevel& Get();                 // what the renderer uses now (all allowed until a game loads its settings)
QualityLevel& Edit();                      // change values directly (then Save() to keep them)

bool  Active();                            // a game loaded its Settings.json (false in the editor)
int   Points();
void  SetPoints(int points);               // every value to that level's (keeps nothing changed by hand)
bool  Set(const std::string& name, double value);    // one value by its Settings.json name; false = no such name
bool  GetValue(const std::string& name, double& value);
std::vector<std::string> Names();          // the Settings.json names, in order

std::string FilePath();                    // <save folder>/Settings.json
bool  Load(int defaultPoints);             // game start: read Settings.json, or make it from defaultPoints
bool  Save();
void  ApplyNow();                          // triple buffering + FPS limit right away (the rest is read every frame)

int   DetectPoints();                      // this computer's hardware points (doesn't change anything)
std::string DetectSummary();               // e.g. "AMD (1002:73df) 12 GB, 16 threads, 32 GB memory"

} // namespace Quality
} // namespace BE
