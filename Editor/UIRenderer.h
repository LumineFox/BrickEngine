// =============================================================================
//  UIRenderer.h  -  Draws UI layers (Scene/UILayer.h) with Dear ImGui's drawing.
//
//    Screen layers: drawn straight over the Game view picture.
//    World layers:  drawn into a texture each frame, then shown as a flat panel
//                   in the 3D scene (Scene view, Game view, stream cameras), with
//                   depth - 3D objects in front of it hide it.
// =============================================================================
#pragma once
#include "Scene/UILayer.h"
#include "imgui.h"

namespace BE {

class Scene;
class Framebuffer;

namespace UIRender {
    void Init();          // hooks the world-layer pass into SceneRenderer
    void Shutdown();      // frees textures + shader (before the OpenGL context goes away)

    // A layer's elements into a draw list: canvas pixel p -> origin + p * scale (call layer.Layout first)
    void DrawLayer(ImDrawList* dl, const UILayer& layer, ImVec2 origin, float scale);
    // Outline + resize handle around an element (editor)
    void DrawSelection(ImDrawList* dl, const UIElement& e, ImVec2 origin, float scale, bool handle);

    // Renders every visible world layer into its texture. Once per frame, before the 3D views.
    void UpdateWorldTextures(Scene& scene);
    void ForgetScene(const Scene* scene);    // a Window Popup's scene closed: free its layer textures
    // Draws the scene's visible screen layers on top of what's in fb (a Window Popup's picture)
    void RenderScreenLayersInto(Framebuffer& fb, Scene& scene);
    // Scene view: outline of world layers (the selected one brighter)
    void DrawWorldLayerGizmos(const Scene& scene, const UILayer* selected, const vec3& cameraPos);

    // Screen-space resize handle size (pixels), shared by drawing and the Game view editing
    constexpr float kHandleSize = 9.0f;
}

} // namespace BE
