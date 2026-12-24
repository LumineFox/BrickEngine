// =============================================================================
//  Shader.h  -  GLSL shader program loaded from one .glsl file.
//
//  File layout (vertex + fragment in one file):
//
//      #type vertex
//      #version 330 core
//      ...
//      #type fragment
//      #version 330 core
//      ...
//
//  Uniforms the engine fills in automatically (declare the ones you need):
//      mat4 be_Model, be_View, be_Projection;  vec3 be_CameraPos;  float be_Time;
//      vec3 be_LightDir, be_LightColor, be_Ambient;
//      int  be_PointLightCount;  vec3 be_PointLightPos[4];  vec3 be_PointLightColor[4];
//      float be_PointLightRange[4];
//
//  Every OTHER float / vec2 / vec3 / vec4 uniform shows up in the Material
//  component so you can tweak it in the Inspector (a vec4 with "color" in its
//  name gets a color picker), and every sampler2D becomes a texture slot.
//
//  Shaders live in the project's Shaders/ folder and can share code:
//      #include "Include/BrickCommon.glsl"     (relative to Shaders/ or this file)
//
//  Variants: the engine compiles a shader once per use. A Skinmesh compiles it
//  with "#define BE_SKINNED", so one file can serve static and skinned meshes:
//      #ifdef BE_SKINNED  ...bone code...  #endif
// =============================================================================
#pragma once
#include "Core/Math.h"
#include "Core/Reflect.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>
#include <filesystem>

namespace BE {

class Shader {
public:
    ~Shader();

    // defines: extra "#define" lines inserted after #version (e.g. {"BE_SKINNED"})
    bool LoadFromFile(const std::string& path, const std::vector<std::string>& defines = {});
    bool LoadFromSource(const std::string& vertexSrc, const std::string& fragmentSrc, const std::string& debugName);

    void Bind() const;
    bool IsValid() const { return m_program != 0; }
    unsigned int Program() const { return m_program; }
    bool UsesFrameBlock() const  { return m_usesFrameBlock; }   // gets per-frame data from the BrickFrame buffer

    void SetInt  (const char* name, int v);
    void SetFloat(const char* name, float v);
    void SetVec2 (const char* name, const vec2& v);
    void SetVec3 (const char* name, const vec3& v);
    void SetVec4 (const char* name, const vec4& v);
    void SetMat4 (const char* name, const mat4& m);
    bool HasUniform(const char* name);

    const std::vector<ShaderProperty>& Properties() const { return m_properties; }
    const std::string& Path() const { return m_path; }
    const std::string& LastError() const { return m_lastError; }

    // Hot reload support
    bool FileChanged() const;
    bool Reload();   // keeps the old program if the new code doesn't compile

private:
    int  Location(const char* name);
    void FindProperties();

    unsigned int m_program = 0;
    std::string  m_path;
    std::string  m_lastError;
    std::filesystem::file_time_type m_fileTime{};
    std::vector<std::string> m_defines;
    std::vector<std::pair<std::string, std::filesystem::file_time_type>> m_includes;   // for hot reload
    // uniform name -> location, looked up without making a std::string (this runs for every draw):
    // an open-addressing table keyed by a hash of the name, with the name kept to rule out collisions
    struct LocationSlot { uint64_t hash = 0; std::string name; int location = -1; bool used = false; };
    std::vector<LocationSlot> m_locations;
    size_t m_locationCount = 0;
    std::vector<ShaderProperty> m_properties;
    bool m_usesFrameBlock = false;
    void ConnectFrameBlock();
};

} // namespace BE
