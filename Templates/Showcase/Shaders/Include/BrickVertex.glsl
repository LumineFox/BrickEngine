// =============================================================================
//  BrickVertex.glsl  -  shared VERTEX-stage code.  #include it inside a
//  "#type vertex" section.  Gives you:
//
//    inputs   aPosition, aNormal, aUV  (+ aJoints, aWeights when skinned)
//    uniforms be_Model (per object), be_View, be_Projection (per frame, BrickFrame.glsl)
//    mat4 BE_ModelMatrix()   model matrix for this vertex - includes the
//                            bones when the shader is compiled for a Skinmesh
//                            (BE_SKINNED is defined by the engine then)
// =============================================================================
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 be_Model;
#include "Include/BrickFrame.glsl"

#ifdef BE_SKINNED
layout(location = 3) in vec4 aJoints;    // up to 4 joint indices
layout(location = 4) in vec4 aWeights;   // their weights
uniform sampler2D be_JointTexture;       // row i = joint i's matrix
uniform int be_JointCount;

mat4 BE_Joint(float index)
{
    int i = clamp(int(index + 0.5), 0, be_JointCount - 1);
    return mat4(texelFetch(be_JointTexture, ivec2(0, i), 0),
                texelFetch(be_JointTexture, ivec2(1, i), 0),
                texelFetch(be_JointTexture, ivec2(2, i), 0),
                texelFetch(be_JointTexture, ivec2(3, i), 0));
}
#endif

mat4 BE_ModelMatrix()
{
#ifdef BE_SKINNED
    float total = aWeights.x + aWeights.y + aWeights.z + aWeights.w;
    if (total > 0.0001)
        return be_Model * (aWeights.x * BE_Joint(aJoints.x) + aWeights.y * BE_Joint(aJoints.y) +
                           aWeights.z * BE_Joint(aJoints.z) + aWeights.w * BE_Joint(aJoints.w));
#endif
    return be_Model;
}
