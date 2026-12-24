// =============================================================================
//  Math.h  -  Vectors, matrices and quaternions (GLM, same math GLSL uses).
//  vec3 = Unity's Vector3, quat = Quaternion, mat4 = Matrix4x4.
// =============================================================================
#pragma once
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/quaternion.hpp>

namespace BE {
    using glm::vec2; using glm::vec3; using glm::vec4;
    using glm::mat3; using glm::mat4; using glm::quat;

    // Euler angles in DEGREES (like the Unity inspector) -> rotation
    inline quat EulerToQuat(const vec3& degrees) { return quat(glm::radians(degrees)); }
    inline vec3 QuatToEuler(const quat& q)       { return glm::degrees(glm::eulerAngles(q)); }

    // Build a matrix from position / euler degrees / scale
    inline mat4 TRS(const vec3& p, const vec3& eulerDeg, const vec3& s)
    {
        return glm::translate(mat4(1.0f), p) * glm::toMat4(EulerToQuat(eulerDeg)) * glm::scale(mat4(1.0f), s);
    }

    struct Ray { vec3 origin; vec3 direction; };
}
