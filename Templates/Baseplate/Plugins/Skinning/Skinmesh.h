// =============================================================================
//  Skinmesh.h  (Plugin)  -  draws a skinned model that bends with its bones.
//  Unity equivalent: SkinnedMeshRenderer.
//
//  1. Give it a Skinmesh Foundation (.sf) - that file targets your .fbx.
//  2. The foundation's skeleton is sent to the Skin Skeleton component on the
//     same brick (added automatically when you add a Skinmesh in the editor).
//  3. Every frame the mesh is deformed on the GPU by the Skin Skeleton's bones.
//  The look comes from the brick's Material (its shader is compiled with
//  BE_SKINNED, so Cornerstone / Toon / Unlit all work on skinned meshes).
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"
#include <memory>
#include <vector>
#include <string>

namespace BE {

class SkinmeshFoundation;
class JointTexture;
class Shader;
class Material;

class Skinmesh : public Component, public IRenderable, public IPickable, public IGizmoSource {
    BRICK_COMPONENT(Skinmesh)
public:
    Skinmesh();
    ~Skinmesh() override;

    std::string foundationPath;     // the .sf file
    bool        castShadows = true;

    SkinmeshFoundation* GetFoundation() const;
    Material* GetMaterial() const;

    void Reflect(Reflector& r) override;
    std::vector<std::string> RequiredComponents() const override { return { "SkinSkeleton", "Material" }; }
    void Render(const RenderContext& ctx) override;
    void RenderShadow(const ShadowContext& sc) override;
    bool IsTransparent() const override;
    int  TransparencyLayer() const override;
    uint64_t SortKey() const override;
    bool Raycast(const Ray& worldRay, float& distance) const override;
    void DrawGizmos(bool selected) override;

private:
    bool UpdateJoints(SkinmeshFoundation* f);   // skeleton pose -> joint texture
    std::unique_ptr<JointTexture> m_joints;
    std::vector<mat4> m_boneMatrices, m_jointMatrices;
};

} // namespace BE
