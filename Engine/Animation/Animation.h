// =============================================================================
//  Animation.h  -  animation files (.anim): values that change over time.
//
//  A clip has tracks; a track changes ONE property of one brick (the animated
//  brick itself, or a brick under it, found by its path like "Arm/Hand"):
//
//    Transform/Position  Transform/Rotation  Transform/Scale     (local, degrees)
//    Brick/Active                                                (on / off)
//    MeshRenderer/Enabled, Skinmesh/Enabled ...                  (a component on / off)
//    Light/Intensity, Camera/Field of View ...                   (any Inspector field)
//    Material/Values/u_Color                                     (material values)
//    SkinSkeleton/Bones/Arm/Rotation                             (one bone of a skeleton)
//
//  Keys are interpolated (on/off and whole numbers jump instead).
//  Made in the "Animation Controller" tab (record, keys, timeline); played by
//  the Animator component (Plugins/Animation), usually through a controller.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <string>
#include <vector>
#include <memory>

namespace BE {
class Brick;

struct AnimKey {
    float time = 0.0f;
    float v[4] = { 0, 0, 0, 0 };
};

struct AnimTrack {
    std::string path;          // brick under the animated one ("" = itself)
    std::string property;      // see the list above
    int  components = 1;       // 1 number .. 4 (a color)
    bool stepped = false;      // on/off or whole numbers: no in-between values
    std::vector<AnimKey> keys; // sorted by time

    void Sample(float time, float out[4]) const;
    void SetKey(float time, const float v[4]);       // adds or replaces (same frame)
    std::string Label() const;                       // "Arm/Hand: Transform/Rotation"
};

struct AnimationClip {
    float length = 1.0f;       // seconds
    float frameRate = 30.0f;   // keys snap to frames in the editor
    bool  loop = true;
    std::vector<AnimTrack> tracks;
    std::string path;          // file it came from

    bool Load(const std::string& file);
    bool Save(const std::string& file = "");
    AnimTrack* Find(const std::string& brickPath, const std::string& property);
    AnimTrack& GetOrAdd(const std::string& brickPath, const std::string& property, int components, bool stepped);

    // Puts the clip's values at `time` onto the animated brick (and the bricks under it)
    void Apply(Brick* root, float time) const;
};

// Reading / writing an animatable property of a brick by its name (uses reflection,
// so it works for every component, including your own scripts)
namespace AnimProperty {
    struct Info { std::string property; int components = 1; bool stepped = false; float value[4] = { 0, 0, 0, 0 }; };
    std::vector<Info> List(Brick* b);                                    // everything that can be animated
    bool   Get(Brick* b, const std::string& property, float out[4], int* components = nullptr, bool* stepped = nullptr);
    bool   Set(Brick* b, const std::string& property, const float v[4]);
    Brick* Resolve(Brick* root, const std::string& path);               // "" = root, "Arm/Hand"
    std::string PathOf(const Brick* root, const Brick* b);              // the reverse
}

// Clips loaded from .anim files (shared, reloaded when the file changes)
namespace AnimationFiles {
    std::shared_ptr<AnimationClip> Get(const std::string& path);
    void Forget(const std::string& path);                                // after the editor saved it
}

} // namespace BE
