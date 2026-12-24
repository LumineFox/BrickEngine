// =============================================================================
//  Reflect.h  -  How a component exposes its fields.
//
//  Every component writes ONE function:
//
//      void Reflect(Reflector& r) override {
//          r.Field("Speed", speed);                       // float
//          r.Field("Jump Height", jump, Range(0, 10));    // slider
//          r.Field("Tint", tint, AsColor());              // color picker (vec4)
//          r.Asset("Model", modelPath, ".obj");           // drag a file from Project
//      }
//
//  The SAME function is used by:  the Inspector (draws widgets), the scene
//  saver (writes JSON) and the scene loader (reads JSON).  That's the C++
//  version of Unity's public / [SerializeField] fields.
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <string>
#include <vector>
#include <map>
#include <cstdint>
#include <initializer_list>

namespace BE {

struct FieldOptions {
    float       min = 0.0f, max = 0.0f;   // min < max  -> draws a slider
    float       speed = 0.05f;            // drag speed in the inspector
    bool        color = false;            // vec3/vec4 shown as a color picker
    bool        readOnly = false;
    const char* tooltip = nullptr;
};
inline FieldOptions Range(float mn, float mx) { FieldOptions o; o.min = mn; o.max = mx; return o; }
inline FieldOptions AsColor()                 { FieldOptions o; o.color = true; return o; }
inline FieldOptions Tooltip(const char* t)    { FieldOptions o; o.tooltip = t; return o; }
inline FieldOptions ReadOnly()                { FieldOptions o; o.readOnly = true; return o; }

// A user-editable uniform found in a GLSL shader (shown under "Material")
struct ShaderProperty {
    enum Type { Float, Vec2, Vec3, Vec4, Color, Texture } type = Float;   // Texture = sampler2D
    std::string name;
    vec4 defaultValue { 0.0f };   // from the GLSL initializer: uniform float x = 0.5;
    int  location = -1;           // the uniform's location in its shader (found once, not on every draw)
    // an empty texture slot gets a neutral texture picked by the slot's name (found once):
    enum DefaultTexture { White, FlatNormal, Black, SoftParticle };
    int  defaultTexture = White;
};

class Reflector {
public:
    virtual ~Reflector();   // defined in the engine: one type info for engine and game code (Android)

    virtual void Field(const char* name, bool& v,        const FieldOptions& o = {}) = 0;
    virtual void Field(const char* name, int& v,         const FieldOptions& o = {}) = 0;
    virtual void Field(const char* name, float& v,       const FieldOptions& o = {}) = 0;
    virtual void Field(const char* name, std::string& v, const FieldOptions& o = {}) = 0;
    virtual void Field(const char* name, vec2& v,        const FieldOptions& o = {}) = 0;
    virtual void Field(const char* name, vec3& v,        const FieldOptions& o = {}) = 0;
    virtual void Field(const char* name, vec4& v,        const FieldOptions& o = {}) = 0;

    // Dropdown. Stored as an int index.
    virtual void Enum(const char* name, int& v, std::initializer_list<const char*> options) = 0;
    // Dropdown whose choices are only known at runtime (e.g. the graphics cards in this computer)
    virtual void EnumList(const char* name, int& v, const std::vector<std::string>& options) { (void)options; Field(name, v); }
    // A file inside Assets/ (path relative to the project). extensions: ".obj;.glsl"
    virtual void Asset(const char* name, std::string& path, const char* extensions) = 0;
    // Reference to another Brick (by its id). 0 = none.
    virtual void BrickRef(const char* name, uint64_t& brickId) = 0;
    // Material values for shader uniforms (name -> value).
    virtual void Properties(const char* name, std::map<std::string, vec4>& values,
                            const std::vector<ShaderProperty>& shaderProps) = 0;
    // Material textures for the shader's sampler2D uniforms (name -> image file).
    virtual void Textures(const char* name, std::map<std::string, std::string>& textures,
                          const std::vector<ShaderProperty>& shaderProps) = 0;

    // ---- Lists: an array of structs (e.g. the bones of a Skin Skeleton) ----
    //   size_t n = bones.size();
    //   if (r.BeginList("Bones", n)) {               // Inspector: false when collapsed
    //       if (r.IsLoading()) bones.resize(n);
    //       for (size_t i = 0; i < n; ++i)
    //           if (r.BeginElement(i, bones[i].name.c_str())) { r.Field("Position", bones[i].position); r.EndElement(); }
    //       r.EndList();                              // only if BeginList returned true
    //   }
    virtual bool BeginList(const char* name, size_t& count) = 0;
    virtual bool BeginElement(size_t index, const char* label) = 0;
    virtual void EndElement() = 0;
    virtual void EndList() = 0;

    // ---- Feature sections ("modules") with an on/off checkbox, like the Particle System's ----
    //   if (r.Module("Noise", noise.enabled)) { r.Field("Noise Strength", noise.strength); r.EndModule(); }
    // The Inspector draws a foldout with a checkbox (the fields are greyed out while it's off);
    // saving/loading always goes through every field. Call EndModule() only when Module returned true.
    // enabled = nullptr: a section that is always on (no checkbox).
    virtual bool Module(const char* name, bool* enabled) { if (enabled) Field(name, *enabled); return true; }
    virtual void EndModule() {}

    // Inspector-only (ignored when saving/loading)
    virtual void Header(const char* /*text*/) {}
    virtual void Info(const char* /*text*/) {}
    virtual bool Button(const char* /*label*/) { return false; }   // true on the frame it's clicked

    // Helper for enum classes:  r.EnumOf("Mode", mode, {"A", "B"});
    template<class E>
    void EnumOf(const char* name, E& value, std::initializer_list<const char*> options) {
        int i = (int)value; Enum(name, i, options); value = (E)i;
    }

    bool IsLoading() const   { return loading; }   // reading a scene / settings file
    bool IsSaving() const    { return saving; }    // writing one
    bool changed = false;    // set when any field was modified
protected:
    bool loading = false;
    bool saving = false;
};

} // namespace BE
