// =============================================================================
//  MeshRenderer.h  (Plugin)  -  draws a mesh with the brick's Material.
//  Unity equivalent: MeshFilter + MeshRenderer.  The look (shader, colors,
//  textures) comes from the Material component on the same brick.
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"
#include <vector>
#include <string>

namespace BE {

class Mesh;
class Material;

class MeshRenderer : public Component, public IRenderable, public IPickable, public IGizmoSource {
    BRICK_COMPONENT(MeshRenderer)
public:
    enum MeshShape { Cube = 0, Sphere, Plane, Cylinder, CustomModel };

    int         shape = Cube;
    std::string modelPath;          // .obj or .fbx, when shape == CustomModel
    bool        castShadows = true;

    std::string MeshPath() const;
    Mesh*       GetMesh() const;
    Material*   GetMaterial() const;   // the Material on this brick (may be null -> default look)

    void Reflect(Reflector& r) override;
    std::vector<std::string> RequiredComponents() const override { return { "Material" }; }

    void Render(const RenderContext& ctx) override;
    void RenderShadow(const ShadowContext& sc) override;
    bool IsTransparent() const override;
    int  TransparencyLayer() const override;
    uint64_t SortKey() const override;
    bool WorldBounds(vec3& min, vec3& max) const override;   // for culling: the mesh's box in the world
    bool Raycast(const Ray& worldRay, float& distance) const override;
    void DrawGizmos(bool selected) override;   // orange outline when selected

private:
    // Looked up once and kept (each draw needs them several times): the mesh until the shape/model or the
    // loaded assets change, the Material until the brick's components change.
    mutable Mesh*       m_mesh = nullptr;
    mutable int         m_meshShape = -1;
    mutable std::string m_meshModel;
    mutable uint64_t    m_meshGeneration = 0;
    mutable Material*   m_material = nullptr;
    mutable uint64_t    m_materialVersion = 0;
public:
    bool cullOffScreen = true;      // not drawn while it's outside the camera's view (off for shaders that move vertices far)
};

} // namespace BE
