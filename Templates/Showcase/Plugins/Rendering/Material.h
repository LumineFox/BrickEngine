// =============================================================================
//  Material.h  (Plugin)  -  how a surface looks: a shader + its values and textures.
//
//  Attach it to a shader (Shaders/ folder): the Inspector then shows every
//  value (colors, numbers) and every texture slot that shader declares.
//  Mesh Renderer and Skinmesh draw with the Material on the same brick.
//
//      auto* m = GetComponent<Material>();
//      m->SetColor("u_Color", {1, 0, 0, 1});
//      m->SetTexture("u_AlbedoMap", "Assets/Textures/Rock.png");
//      m->blendMode = Material::Transparent;  m->SetFloat("u_Opacity", 0.5f);
//
//  Material files (.mat): Project > Create > Material, or "Save as Material File"
//  in the Inspector. Drag a .mat onto bricks: they all SHARE it - one copy in
//  memory, edit it once and every brick changes, and the renderer draws them
//  together without setting the material up again for each one.
//  (A script changing the color of one brick gives that brick its own copy.)
// =============================================================================
#pragma once
#include "Scene/Component.h"
#include <map>
#include <string>

namespace BE {

class Shader;

class Material : public Component {
    BRICK_COMPONENT(Material)
public:
    // Additive (glow: fire, sparks, magic) and Multiply (darken) are drawn with the transparent things
    enum BlendMode { Opaque = 0, Cutout = 1, Transparent = 2, Additive = 3, Multiply = 4 };

    std::string shaderPath = "Shaders/Cornerstone.glsl";
    int  blendMode = Opaque;
    int  transparencyLayer = 0;       // Transparent only: higher layers draw on top of lower ones
    std::map<std::string, vec4>        values;     // uniform name -> value
    std::map<std::string, std::string> textures;   // uniform name -> image file
    std::string materialFile;                       // a .mat file: when set, it's used instead of the values above

    // The material to draw with: the shared .mat file's, or this one
    const Material* Resolved() const;
    Shader* GetShader(bool skinned = false) const;
    bool IsTransparent() const { return Resolved()->blendMode >= Transparent; }
    int  Layer() const         { return Resolved()->transparencyLayer; }
    // Stops sharing the .mat: copies its values into this brick
    void MakeUnique();
    // Writes this material to a .mat file and links it
    bool SaveAsFile(const std::string& matPath);
    // For sorting draws: same number = same shader + material
    uint64_t SortKey(bool skinned) const;

    void SetColor(const std::string& uniform, const vec4& c)          { values[uniform] = c; }
    void SetFloat(const std::string& uniform, float v)                { values[uniform] = vec4(v, 0, 0, 0); }
    void SetTexture(const std::string& uniform, const std::string& p) { textures[uniform] = p; }
    vec4 GetValue(const std::string& uniform, const vec4& fallback = vec4(0.0f)) const;

    // Sets the material's values + textures (and be_BlendMode) on a bound shader.
    // Works with material == nullptr too (shader defaults, empty textures).
    static void Apply(const Material* material, Shader* shader);
    // Sets how the GPU mixes the color with what's behind it (Transparent / Additive / Multiply)
    static void SetBlendState(int blendMode);
    // Same, for any values/textures (used by Scene Settings for the sky shader)
    static void ApplyValues(Shader* shader, const std::map<std::string, vec4>* values,
                            const std::map<std::string, std::string>* textures, int blendMode);

    void Reflect(Reflector& r) override;
    void ReflectData(Reflector& r);    // shader, blend mode, values, textures (what a .mat file holds)

private:
    // Looked up once and kept (these run several times per draw): the shared .mat (checked again on each new
    // render pass, so edits to the file still show up), and the shader for each variant.
    mutable const Material* m_resolved = nullptr;
    mutable std::string     m_resolvedFile;
    mutable unsigned int    m_resolvedPass = 0;
    mutable Shader*         m_shader[2] = { nullptr, nullptr };    // [skinned]
    mutable std::string     m_shaderPathSeen[2];
    mutable uint64_t        m_shaderGeneration[2] = { 0, 0 };
};

// Shared materials loaded from .mat files (one per file, reloaded when the file changes)
// Particle Materials (.pmat) are the same thing as .mat files, made for Particle Systems:
// they start with a particle shader (Shaders/Particles/) and Additive blending.
namespace MaterialFiles {
    Material* Get(const std::string& matPath);       // null if it can't be read
    bool      Save(const std::string& matPath);      // writes the shared copy back to the file
    bool      Create(const std::string& matPath, const Material* from = nullptr);
}

} // namespace BE
