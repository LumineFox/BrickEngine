#include "EditorCamera.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace BE {

vec3 EditorCamera::Forward() const
{
    float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(vec3(std::cos(p) * std::sin(y), std::sin(p), -std::cos(p) * std::cos(y)));
}
vec3 EditorCamera::Right()    const { return glm::normalize(glm::cross(Forward(), vec3(0, 1, 0))); }
vec3 EditorCamera::Up()       const { return glm::cross(Right(), Forward()); }
vec3 EditorCamera::Position() const { return pivot - Forward() * distance; }
mat4 EditorCamera::View()     const { return glm::lookAt(Position(), pivot, vec3(0, 1, 0)); }

mat4 EditorCamera::Projection(float aspect) const
{
    float nearClip = std::max(0.01f, distance * 0.002f);
    return glm::perspective(glm::radians(fov), aspect, nearClip, 5000.0f);
}

void EditorCamera::Frame(const vec3& center, float radius)
{
    pivot = center;
    distance = std::max(radius, 0.25f) * 2.5f;
}

bool EditorCamera::Update(float dt, bool hovered, bool keyboard)
{
    ImGuiIO& io = ImGui::GetIO();
    const float lookSpeed = 0.25f;

    // Start a drag only when the mouse is over the view; keep it going after.
    if (hovered) {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) m_looking = true;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) { if (io.KeyShift) m_panning = true; else m_orbiting = true; }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && io.KeyAlt) m_orbiting = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) m_looking = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) m_panning = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_orbiting = false;

    vec2 delta(io.MouseDelta.x, io.MouseDelta.y);

    // ---- WASD: move the camera (no mouse button needed). Not while Ctrl/Alt
    //      is held, so shortcuts like Ctrl+S / Ctrl+D still work.
    bool moved = false;
    if ((keyboard || m_looking) && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper && !io.WantTextInput) {
        vec3 move(0.0f);
        if (ImGui::IsKeyDown(ImGuiKey_W)) move += Forward();
        if (ImGui::IsKeyDown(ImGuiKey_S)) move -= Forward();
        if (ImGui::IsKeyDown(ImGuiKey_D)) move += Right();
        if (ImGui::IsKeyDown(ImGuiKey_A)) move -= Right();
        if (ImGui::IsKeyDown(ImGuiKey_E)) move += vec3(0, 1, 0);
        if (ImGui::IsKeyDown(ImGuiKey_Q)) move -= vec3(0, 1, 0);
        if (move != vec3(0.0f)) {
            pivot += move * flySpeed * (io.KeyShift ? 3.0f : 1.0f) * dt;   // moving the pivot moves the camera with it
            moved = true;
        }
    }

    if (m_looking) {
        // First-person look: rotate around the camera position, not the pivot
        vec3 pos = Position();
        yaw   += delta.x * lookSpeed;
        pitch -= delta.y * lookSpeed;
        pitch = std::clamp(pitch, -89.0f, 89.0f);
        if (hovered && io.MouseWheel != 0.0f)   // wheel while looking = change move speed
            flySpeed = std::clamp(flySpeed * (io.MouseWheel > 0 ? 1.2f : 0.83f), 0.5f, 200.0f);
        pivot = pos + Forward() * distance;
    }
    else if (m_orbiting) {
        yaw   += delta.x * lookSpeed;
        pitch -= delta.y * lookSpeed;
        pitch = std::clamp(pitch, -89.0f, 89.0f);
    }
    else if (m_panning) {
        float scale = distance * 0.0018f;
        pivot += (-Right() * delta.x + Up() * delta.y) * scale;
    }
    else if (hovered && io.MouseWheel != 0.0f) {
        distance *= io.MouseWheel > 0 ? 0.85f : 1.0f / 0.85f;
        distance = std::clamp(distance, 0.1f, 2000.0f);
    }
    return m_looking || m_panning || m_orbiting || moved;
}

} // namespace BE
