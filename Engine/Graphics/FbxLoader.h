// =============================================================================
//  FbxLoader.h  -  Reads .fbx files (binary or ASCII) using ufbx.
//    LoadStatic  : one merged, non-animated mesh (Mesh Renderer "Custom Model")
//    LoadSkinned : skinned triangles + skeleton (used by Skinmesh Foundation)
//  Units are converted to meters and axes to Y-up, like the rest of the engine.
// =============================================================================
#pragma once
#include "Graphics/SkinmeshFoundation.h"
#include <string>

namespace BE {
class Mesh;

namespace Fbx {
    Mesh* LoadStatic(const std::string& path);

    struct SkinData {
        std::vector<FoundationBone> bones;
        std::vector<SkinJoint>      joints;
        std::vector<SkinVertex>     vertices;
        std::vector<uint32_t>       indices;
    };
    bool LoadSkinned(const std::string& path, int maxWeightsPerVertex, SkinData& out, std::string& error);
}
}
