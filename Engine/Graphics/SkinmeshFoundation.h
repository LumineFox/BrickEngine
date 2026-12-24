// =============================================================================
//  SkinmeshFoundation.h  -  ".sf" files: the bridge between an FBX skin mesh
//  and the engine.
//
//  A .sf file is small, readable JSON that TARGETS a skinned model:
//
//      {
//        "format": "SkinmeshFoundation",
//        "version": 1,
//        "model": "Assets/Models/Noodle.fbx",
//        "importScale": 1.0,
//        "maxWeightsPerVertex": 4
//      }
//
//  The foundation interprets the .fbx: it builds the skinned triangles (each
//  vertex knows which bones move it, and how much) and the skeleton (bone
//  names, parents, rest pose).  The Skinmesh component draws it; the Skin
//  Skeleton component receives the skeleton as one long editable bone array.
//
//  Change the .sf or the .fbx while the editor runs and it reloads.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <string>
#include <vector>
#include <memory>
#include <filesystem>

namespace BE {

class Mesh;

struct FoundationBone {
    std::string name;
    int  parent = -1;          // index into bones[], -1 = top of the skeleton
    vec3 position { 0.0f };    // rest pose, relative to the parent
    quat rotation { 1, 0, 0, 0 };
    vec3 scale { 1.0f };
};

// A "joint" ties skinned vertices to a bone. Matrix used for skinning:
//   boneModelMatrix(bone) * inverseBind
struct SkinJoint {
    int  bone = -1;
    mat4 inverseBind { 1.0f };
};

struct SkinVertex {
    vec3 position;
    vec3 normal;
    vec2 uv;
    vec4 joints;     // up to 4 joint indices (stored as floats)
    vec4 weights;    // matching weights, sum = 1
};

class SkinmeshFoundation {
public:
    ~SkinmeshFoundation();

    bool Load(const std::string& sfPath);
    bool Reload() { return Load(path); }
    bool FileChanged() const;            // the .sf or its .fbx was saved
    void Draw() const;                   // draws the skinned triangles (shader must do the skinning)

    std::string path;                    // the .sf file
    std::string modelPath;               // the .fbx it targets
    float       importScale = 1.0f;
    int         maxWeights = 4;
    std::string lastError;

    std::vector<FoundationBone> bones;
    std::vector<SkinJoint>      joints;
    std::vector<SkinVertex>     vertices;
    std::vector<uint32_t>       indices;
    uint64_t                    structureHash = 0;   // bone names + parents (to see if a skeleton still fits)

    // Rest-pose copy of the mesh: used for click-picking and bounds
    Mesh* RestPoseMesh() const { return m_restMesh.get(); }

    // bones[] rest pose -> model-space matrices (parents first)
    void RestModelMatrices(std::vector<mat4>& out) const;

    // Writes a new .sf next to an .fbx (Project window: right-click > Create Skinmesh Foundation)
    static bool CreateFoundationFile(const std::string& sfPath, const std::string& modelPath, float importScale = 1.0f);

private:
    void Upload();
    unsigned int m_vao = 0, m_vbo = 0, m_ebo = 0;
    std::unique_ptr<Mesh> m_restMesh;
    std::filesystem::file_time_type m_sfTime {}, m_modelTime {};
};

} // namespace BE
