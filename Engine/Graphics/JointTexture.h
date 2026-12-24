// =============================================================================
//  JointTexture.h  -  Sends skinning matrices to the GPU.
//  One matrix per texture row (4 RGBA float texels = 4 columns), read in GLSL
//  with texelFetch.  Works on every OpenGL 3.3 GPU with any number of bones.
//
//  GLSL side (see Shaders/Include/BrickVertex.glsl):
//      uniform sampler2D be_JointTexture;
//      mat4 Joint(int i) { return mat4(texelFetch(be_JointTexture, ivec2(0, i), 0), ...); }
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <vector>

namespace BE {

class Shader;

class JointTexture {
public:
    ~JointTexture();
    void Upload(const std::vector<mat4>& matrices);
    // Binds to texture unit 0 and sets be_JointTexture / be_JointCount on the shader
    void Bind(Shader* shader) const;
private:
    unsigned int m_texture = 0;
    int m_rows = 0;
};

} // namespace BE
