// =============================================================================
//  SceneRenderer.h  -  Draws a scene by asking every component that implements
//  IRenderable / ILightSource (see RenderHooks.h) to do its part.
// =============================================================================
#pragma once
#include "Scene/Scene.h"
#include "Rendering/RenderHooks.h"

namespace BE {

namespace SceneRenderer {
    // Renders into whatever framebuffer is currently bound.
    void Render(const Scene& scene, const RenderView& view);

    // The camera the Game view uses (highest depth, not streaming), or null.
    ICameraSource* FindMainCamera(const Scene& scene);

    // Renders every camera that streams into a Stream Texture (.stex),
    // respecting each camera's resolution and frame rate, then runs the IFrameRenderer components
    // (the VR Rig's eyes). time = seconds. Hosts call it once per frame.
    void RenderStreamCameras(const Scene& scene, double time, bool playing);

    // Click-picking: closest brick the ray hits (bricks without a mesh get a small sphere;
    // bricks hidden from the Foundation Explorer can't be picked).
    Brick* Pick(const Scene& scene, const Ray& worldRay);

    // Editor gizmos (colliders, camera frustums, lights).
    void DrawGizmos(const Scene& scene, const Brick* selected);

    // Bakes the environment's sky into 3 ambient colors (from above / horizon / below)
    bool BakeSkyAmbient(IEnvironmentSource& env, const LightEnvironment& lights, vec3& sky, vec3& equator, vec3& ground);

    // Frees the shadow map + internal shaders (before the OpenGL context goes away)
    void Shutdown();

    // Extra drawing after the transparent objects, before post-processing: the editor
    // draws world-space UI layers here (so 3D objects in front of them hide them).
    using ExtraPass = void (*)(const Scene& scene, const RenderContext& ctx);
    void SetWorldUIPass(ExtraPass pass);

    // Several views of the same moment (a headset's two eyes): between Begin and End, the first Render draws the sun's
    // shadow map and the others use it (the eyes are a few centimetres apart: the same shadows, half the work).
    void BeginSharedShadows();
    void EndSharedShadows();

    // A frame renderer (the VR Rig) shows one of its finished pictures in the Game view / game window instead of that
    // view drawing the scene a third time: call it each frame, after drawing. It counts for that frame only.
    void SetMirror(unsigned int texture, int width, int height);
    bool TakeMirror(unsigned int& texture, int& width, int& height);   // the Game view: this frame's mirror, if any
}

} // namespace BE
