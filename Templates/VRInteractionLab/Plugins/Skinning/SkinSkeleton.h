// =============================================================================
//  SkinSkeleton.h  (Plugin)  -  the bones of a Skinmesh, as one long array.
//
//  The Skinmesh Foundation (.sf) sends the skeleton structure here: every bone
//  of the model, in order (parents before children), with its local
//  position / rotation / scale.  Change any bone - in the Inspector or from a
//  script - and the Skinmesh on the same brick bends right away.
//
//      auto* sk = GetComponent<SkinSkeleton>();
//      int arm = sk->FindBone("LeftArm");
//      sk->bones[arm].rotation.z = 45.0f;            // degrees
//
//  (Brickgamelibs: Skins::SetBoneRotation(brick, "LeftArm", {0, 0, 45}) )
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"
#include <vector>
#include <string>

namespace BE {

class SkinmeshFoundation;

struct SkinBone {
    std::string name;
    int  parent = -1;            // index in bones[], -1 = top of the skeleton
    vec3 position { 0.0f };      // local (relative to the parent bone)
    vec3 rotation { 0.0f };      // local, Euler degrees
    vec3 scale { 1.0f };
};

class SkinSkeleton : public Component, public IGizmoSource {
    BRICK_COMPONENT(SkinSkeleton)
public:
    std::vector<SkinBone> bones;          // the whole skeleton - edit freely
    bool  showBones = true;               // draw the skeleton in the Scene view
    int   highlightBone = -1;             // draw this bone bigger (-1 = none)

    // ---- Structure (filled by the Skinmesh from its foundation) ----
    std::string foundation;               // the .sf the bones came from
    std::string structureId;              // detects when the .fbx's bones changed
    float       modelScale = 1.0f;        // the foundation's import scale (set every frame)

    bool Matches(const SkinmeshFoundation& f) const;
    void BuildFrom(const SkinmeshFoundation& f);   // "receive" the skeleton (resets the pose)
    void ResetToRestPose();                        // back to the pose in the .fbx

    // ---- Queries ----
    int  FindBone(const std::string& name) const;  // -1 if not found
    void ComputeModelMatrices(std::vector<mat4>& out) const;   // bone -> model space
    mat4 BoneWorldMatrix(int index) const;         // bone -> world space
    vec3 BoneWorldPosition(int index) const;

    void Reflect(Reflector& r) override;
    void DrawGizmos(bool selected) override;
};

} // namespace BE
