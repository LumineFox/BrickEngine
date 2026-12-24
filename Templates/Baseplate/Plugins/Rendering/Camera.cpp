#include "Rendering/Camera.h"
#include "Graphics/DebugDraw.h"
#include "Scene/Brick.h"
#include <algorithm>

namespace BE {

mat4 Camera::ViewMatrix() const
{
    // Use position + rotation only (scaling a camera brick shouldn't stretch the view)
    mat4 world = GetBrick()->WorldMatrix();
    vec3 pos = vec3(world[3]);
    vec3 forward = glm::normalize(vec3(world * vec4(0, 0, -1, 0)));
    vec3 up = glm::normalize(vec3(world * vec4(0, 1, 0, 0)));
    return glm::lookAt(pos, pos + forward, up);
}

mat4 Camera::ProjectionMatrix(float aspect) const
{
    if (orthographic) {
        float h = orthographicSize, w = h * aspect;
        return glm::ortho(-w, w, -h, h, nearClip, farClip);
    }
    return glm::perspective(glm::radians(fieldOfView), aspect, nearClip, farClip);
}

CameraView Camera::GetCameraView(float aspect) const
{
    CameraView v;
    v.view = ViewMatrix();
    v.projection = ProjectionMatrix(aspect);
    v.position = GetBrick()->WorldPosition();
    v.clearColor = clearColor;
    v.drawSky = (clearMode == 0);
    return v;
}

void Camera::DrawGizmos(bool selected)
{
    // Short frustum preview (far plane clamped so it doesn't fill the scene)
    Camera copy = *this;
    copy.farClip = std::min(farClip, selected ? 10.0f : 2.0f);
    mat4 vp = copy.ProjectionMatrix(16.0f / 9.0f) * ViewMatrix();
    DebugDraw::Frustum(glm::inverse(vp), selected ? vec4(1, 1, 1, 0.9f) : vec4(1, 1, 1, 0.35f));
}

void Camera::Reflect(Reflector& r)
{
    r.Field("Orthographic", orthographic);
    if (orthographic) r.Field("Size", orthographicSize);
    else              r.Field("Field Of View", fieldOfView, Range(1.0f, 179.0f));
    r.Field("Near", nearClip);
    r.Field("Far", farClip);
    r.Enum("Clear With", clearMode, { "Skybox (Scene Settings)", "Solid Color" });
    if (clearMode == 1 || r.IsLoading() || r.IsSaving()) r.Field("Background", clearColor, AsColor());
    r.Field("Depth", depth, Tooltip("The camera with the highest depth renders the Game view"));
    r.Header("Output");
    r.Asset("Stream To", streamTo, ".stex");
    r.Field("Resolution Width", resolutionWidth, Tooltip("0 = match the Game view (or the Stream Texture's size)"));
    r.Field("Resolution Height", resolutionHeight, Tooltip("0 = match the Game view (or the Stream Texture's size)"));
    r.Field("Frame Rate", frameRate, Tooltip("Pictures per second. 0 = use the Stream Texture's frameRate (or every frame for the Game view). Lower = cheaper (e.g. 15 for a security monitor)"));
    if (!r.IsLoading() && !r.IsSaving())
        r.Info(streamTo.empty() ? "Renders the Game view." : "Streams into the Stream Texture (not the Game view).");
}

REGISTER_COMPONENT(Camera, "Rendering/Camera")

} // namespace BE
