// Camera.h (Plugin) - what the Game view renders from - or, with "Stream To",
// a camera that streams its picture into a Stream Texture (.stex) file that
// materials can show (monitors, security cams, minimaps).
#pragma once
#include "Scene/Component.h"
#include "Rendering/RenderHooks.h"
#include <string>

namespace BE {

class Camera : public Component, public ICameraSource, public IGizmoSource {
    BRICK_COMPONENT(Camera)
public:
    float fieldOfView = 60.0f;      // degrees, vertical
    float nearClip = 0.1f;
    float farClip = 1000.0f;
    bool  orthographic = false;
    float orthographicSize = 5.0f;  // half the visible height, in units
    int   clearMode = 0;          // 0 = Skybox (Scene Settings), 1 = Solid Color
    vec4  clearColor { 0.19f, 0.30f, 0.47f, 1.0f };
    int   depth = 0;                // highest depth = the camera the Game view uses
    std::string streamTo;           // .stex file: render into it instead of the Game view
    int   resolutionWidth = 0;      // 0 = fit the view (or the .stex file's size)
    int   resolutionHeight = 0;
    float frameRate = 0.0f;         // pictures per second, 0 = the Stream Texture's frameRate (or every frame)

    mat4 ViewMatrix() const;
    mat4 ProjectionMatrix(float aspect) const;

    void Reflect(Reflector& r) override;
    CameraView GetCameraView(float aspect) const override;
    int  CameraDepth() const override { return depth; }
    std::string StreamTarget() const override { return streamTo; }
    int   ResolutionWidth() const override  { return resolutionWidth; }
    int   ResolutionHeight() const override { return resolutionHeight; }
    float FrameRate() const override        { return frameRate; }
    void DrawGizmos(bool selected) override;
};

} // namespace BE
