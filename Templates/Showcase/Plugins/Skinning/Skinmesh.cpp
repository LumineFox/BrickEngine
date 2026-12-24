#include "Skinning/Skinmesh.h"
#include "Skinning/SkinSkeleton.h"
#include "Rendering/Material.h"
#include "Graphics/SkinmeshFoundation.h"
#include "Graphics/JointTexture.h"
#include "Graphics/Assets.h"
#include "Graphics/DebugDraw.h"
#include "Graphics/Mesh.h"
#include "Scene/Brick.h"
#include <cstdio>

namespace BE {

Skinmesh::Skinmesh() : m_joints(new JointTexture()) {}
Skinmesh::~Skinmesh() = default;

SkinmeshFoundation* Skinmesh::GetFoundation() const { return Assets::GetFoundation(foundationPath); }
Material*           Skinmesh::GetMaterial() const   { return GetComponent<Material>(); }

void Skinmesh::Reflect(Reflector& r)
{
    r.Asset("Foundation (.sf)", foundationPath, ".sf");
    r.Field("Cast Shadows", castShadows);
    if (!r.IsLoading() && !r.IsSaving()) {
        SkinmeshFoundation* f = GetFoundation();
        if (foundationPath.empty())             r.Info("Drag a .sf file here. (Project window: right-click an .fbx > Create Skinmesh Foundation)");
        else if (!f)                            r.Info("Couldn't load the foundation - see Logs.");
        else if (!GetComponent<SkinSkeleton>()) r.Info("Add a Skin Skeleton component to pose the bones.");
        else {
            char buf[256];
            std::snprintf(buf, sizeof(buf), "%s: %zu bones, %zu triangles", f->modelPath.c_str(), f->bones.size(), f->indices.size() / 3);
            r.Info(buf);
        }
    }
}

bool Skinmesh::UpdateJoints(SkinmeshFoundation* f)
{
    // The foundation sends its skeleton to the Skin Skeleton (only when the
    // structure is new or changed, so your pose edits are kept).
    SkinSkeleton* skeleton = GetComponent<SkinSkeleton>();
    if (skeleton) {
        if (!skeleton->Matches(*f)) skeleton->BuildFrom(*f);
        skeleton->modelScale = f->importScale;
        skeleton->ComputeModelMatrices(m_boneMatrices);
    } else {
        f->RestModelMatrices(m_boneMatrices);   // no skeleton: rest pose
    }
    // joint matrix = bone (model space) * inverse bind
    m_jointMatrices.resize(f->joints.size());
    for (size_t j = 0; j < f->joints.size(); ++j) {
        int bone = f->joints[j].bone;
        mat4 boneM = (bone >= 0 && bone < (int)m_boneMatrices.size()) ? m_boneMatrices[(size_t)bone] : mat4(1.0f);
        m_jointMatrices[j] = boneM * f->joints[j].inverseBind;
    }
    m_joints->Upload(m_jointMatrices);
    return true;
}

void Skinmesh::Render(const RenderContext& ctx)
{
    SkinmeshFoundation* f = GetFoundation();
    if (!f) return;
    UpdateJoints(f);
    const Material* mat = GetMaterial();
    Shader* shader = mat ? mat->GetShader(/*skinned*/ true) : Assets::GetShader(Assets::DefaultShader, true);
    shader->Bind();
    ApplyEngineUniforms(shader, ctx, GetBrick()->WorldMatrix() * glm::scale(mat4(1.0f), vec3(f->importScale)));
    m_joints->Bind(shader);
    Material::Apply(mat, shader);
    f->Draw();
}

void Skinmesh::RenderShadow(const ShadowContext& sc)
{
    if (!castShadows) return;
    SkinmeshFoundation* f = GetFoundation();
    if (!f) return;
    UpdateJoints(f);
    Shader* shader = ShadowCasterShader(true);
    shader->Bind();
    shader->SetMat4("be_Model", GetBrick()->WorldMatrix() * glm::scale(mat4(1.0f), vec3(f->importScale)));
    shader->SetMat4("be_LightViewProj", sc.lightViewProj);
    m_joints->Bind(shader);
    f->Draw();
}

bool Skinmesh::IsTransparent() const     { const Material* m = GetMaterial(); return m && m->IsTransparent(); }
int  Skinmesh::TransparencyLayer() const { const Material* m = GetMaterial(); return m ? m->Layer() : 0; }

bool Skinmesh::Raycast(const Ray& worldRay, float& distance) const
{
    SkinmeshFoundation* f = GetFoundation();
    if (!f || !f->RestPoseMesh()) return false;
    mat4 model = GetBrick()->WorldMatrix() * glm::scale(mat4(1.0f), vec3(f->importScale));
    return RaycastMesh(f->RestPoseMesh(), model, worldRay, distance);   // rest pose: close enough for clicking
}

void Skinmesh::DrawGizmos(bool selected)
{
    if (!selected) return;
    SkinmeshFoundation* f = GetFoundation();
    if (!f || !f->RestPoseMesh()) return;
    mat4 model = GetBrick()->WorldMatrix() * glm::scale(mat4(1.0f), vec3(f->importScale));
    DebugDraw::Box(model, f->RestPoseMesh()->boundsMin, f->RestPoseMesh()->boundsMax, vec4(1.0f, 0.6f, 0.1f, 0.6f));
}

uint64_t Skinmesh::SortKey() const { const Material* m = GetMaterial(); return m ? m->SortKey(true) : 0; }

REGISTER_COMPONENT(Skinmesh, "Skinning/Skinmesh")

} // namespace BE
