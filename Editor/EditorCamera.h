// =============================================================================
//  EditorCamera.h  -  The Scene view camera.
//    W / A / S / D ............. move (whenever the Scene view is focused or hovered)
//    Q / E ..................... down / up        (hold Shift = faster)
//    Middle mouse + drag ....... rotate the scene (orbit around the point you look at)
//    Shift + Middle mouse drag . pan
//    Right mouse + drag ........ look around (first person)
//    Alt + Left mouse + drag ... orbit too
//    Mouse wheel ............... zoom  (while right-dragging: change move speed)
//    F ......................... frame the selected brick
// =============================================================================
#pragma once
#include "Core/Math.h"

namespace BE {

class EditorCamera {
public:
    vec3  pivot { 0.0f, 0.5f, 0.0f };
    float distance = 10.0f;
    float yaw = -35.0f;     // degrees
    float pitch = -25.0f;   // degrees
    float fov = 60.0f;
    float flySpeed = 6.0f;

    // hovered: mouse is over the scene view; keyboard: the view may use WASD.
    // Returns true while the camera is being driven (so the view can ignore clicks).
    bool Update(float dt, bool hovered, bool keyboard);

    void Frame(const vec3& center, float radius);

    vec3 Position() const;
    vec3 Forward() const;
    vec3 Right() const;
    vec3 Up() const;
    mat4 View() const;
    mat4 Projection(float aspect) const;

private:
    bool m_looking = false, m_panning = false, m_orbiting = false;
};

} // namespace BE
