#include "Rendering/MeshRenderer.h"
#include "Rendering/Material.h"
#include "Graphics/Assets.h"
#include "Graphics/DebugDraw.h"
#include "Scene/Brick.h"
#include "Scene/Scene.h"
#include "Graphics/Mesh.h"

namespace BE {

std::string MeshRenderer::MeshPath() const
{
    switch (shape) {
        case Cube:     return "builtin:Cube";
        case Sphere:   return "builtin:Sphere";
        case Plane:    return "builtin:Plane";
        case Cylinder: return "builtin:Cylinder";
        default:       return modelPath;
    }
}

Mesh* MeshRenderer::GetMesh() const
{
    bool same = m_mesh && m_meshShape == shape && m_meshGeneration == Assets::Generation() &&
                (shape != CustomModel || m_meshModel == modelPath);
    if (same) return m_mesh;
    m_mesh = Assets::GetMesh(MeshPath());        // (not kept while it's missing: it's looked for again next time)
    m_meshShape = shape;
    m_meshModel = modelPath;
    m_meshGeneration = Assets::Generation();
    return m_mesh;
}

Material* MeshRenderer::GetMaterial() const
{
    // the brick's components only change when the scene's structure does (Scene::StructureVersion)
    Scene* scene = GetScene();
    uint64_t version = scene ? scene->StructureVersion() : 0;
    if (!scene || version != m_materialVersion) {
        m_material = GetComponent<Material>();
        m_materialVersion = version;
    }
    return m_material;
}

bool MeshRenderer::WorldBounds(vec3& min, vec3& max) const
{
    if (!cullOffScreen) return false;                // "always drawn"
    Mesh* mesh = GetMesh();
    if (!mesh) return false;
    TransformBounds(GetBrick()->WorldMatrix(), mesh->boundsMin, mesh->boundsMax, min, max);
    return true;
}

void MeshRenderer::Reflect(Reflector& r)
{
    r.Enum("Mesh", shape, { "Cube", "Sphere", "Plane", "Cylinder", "Custom Model (.obj / .fbx)" });
    if (shape == CustomModel || r.IsLoading() || r.IsSaving())
        r.Asset("Model", modelPath, ".obj;.fbx;.FBX");
    r.Field("Cast Shadows", castShadows);
    r.Field("Off-Screen Culling", cullOffScreen, Tooltip("Not drawn while it's outside the camera's view (faster). Turn it off if this "
                                                        "object's shader moves its vertices far (wind, waves) and it vanishes at the screen edge."));
    if (!r.IsLoading() && !r.IsSaving() && !GetMaterial())
        r.Info("No Material on this brick - using the default look. (Add Component > Rendering > Material)");
}

void MeshRenderer::Render(const RenderContext& ctx)
{
    Mesh* mesh = GetMesh();
    if (!mesh) return;
    const Material* mat = GetMaterial();
    Shader* shader = mat ? mat->GetShader(false) : Assets::GetShader(Assets::DefaultShader);
    shader->Bind();
    ApplyEngineUniforms(shader, ctx, GetBrick()->WorldMatrix());
    Material::Apply(mat, shader);
    mesh->Draw();
}

void MeshRenderer::RenderShadow(const ShadowContext& sc)
{
    if (!castShadows) return;
    Mesh* mesh = GetMesh();
    if (!mesh) return;
    Shader* shader = ShadowCasterShader(false);
    shader->Bind();
    shader->SetMat4("be_Model", GetBrick()->WorldMatrix());
    shader->SetMat4("be_LightViewProj", sc.lightViewProj);
    mesh->Draw();
}

bool MeshRenderer::IsTransparent() const     { const Material* m = GetMaterial(); return m && m->IsTransparent(); }
int  MeshRenderer::TransparencyLayer() const { const Material* m = GetMaterial(); return m ? m->Layer() : 0; }

bool MeshRenderer::Raycast(const Ray& worldRay, float& distance) const
{
    return RaycastMesh(GetMesh(), GetBrick()->WorldMatrix(), worldRay, distance);
}

void MeshRenderer::DrawGizmos(bool selected)
{
    if (!selected) return;
    if (Mesh* mesh = GetMesh())
        DebugDraw::Box(GetBrick()->WorldMatrix(), mesh->boundsMin, mesh->boundsMax, vec4(1.0f, 0.6f, 0.1f, 1.0f));
}

uint64_t MeshRenderer::SortKey() const { const Material* m = GetMaterial(); return m ? m->SortKey(false) : 0; }

REGISTER_COMPONENT(MeshRenderer, "Rendering/Mesh Renderer")

} // namespace BE
