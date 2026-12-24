// =============================================================================
//  RenderHooks.h  -  How Plugins plug into rendering, the Game view, picking
//  and gizmos.  The editor never includes plugin headers; it only knows these
//  interfaces.  A plugin component inherits Component + any of them:
//
//      class MeshRenderer : public Component, public IRenderable, public IPickable
//      class Camera       : public Component, public ICameraSource, public IGizmoSource
//      class Light        : public Component, public ILightSource, public IGizmoSource
//      class SceneSettings: public Component, public IEnvironmentSource   (sky, ambient, fog, bake)
// =============================================================================
#pragma once
#include "Core/Math.h"
#include <string>

namespace BE {
class Framebuffer;

class Shader;
class Mesh;

struct RenderView {
    mat4  view { 1.0f };
    mat4  projection { 1.0f };
    vec3  cameraPosition { 0.0f };
    vec4  clearColor { 0.19f, 0.30f, 0.47f, 1.0f };
    float time = 0.0f;
    bool  wireframe = false;
    bool  drawSky = true;     // false = clear with clearColor even if the scene has a sky
    // Post-processing (Scene Settings): needs the framebuffer being drawn into
    const Framebuffer* target = nullptr;
    bool  postProcess = true;
};

struct LightEnvironment {
    static const int MaxPointLights = 8;      // point + spot lights together
    bool  haveSun = false;
    vec3  sunDir { -0.3f, -1.0f, -0.2f };
    vec3  sunColor { 0.0f };
    // Sun shadows (filled by the Light component, used by SceneRenderer)
    bool  sunShadows = false;
    float shadowStrength = 0.85f;     // 0 = no darkening, 1 = black shadows
    float shadowDistance = 30.0f;     // how far from the camera shadows reach
    float shadowSoftness = 1.5f;      // blur radius in shadow-map texels
    mat4  lightViewProj { 1.0f };     // world -> shadow map (set by SceneRenderer)
    unsigned int shadowTexture = 0;
    vec3  ambient { 0.22f, 0.24f, 0.28f };        // horizon ("equator") ambient
    vec3  ambientSky { 0.22f, 0.24f, 0.28f };     // light from above
    vec3  ambientGround { 0.22f, 0.24f, 0.28f };  // light from below
    // Fog (0 = off, 1 = linear start..end, 2 = exponential density)
    int   fogMode = 0;
    vec3  fogColor { 0.6f, 0.65f, 0.7f };
    float fogStart = 10.0f, fogEnd = 80.0f, fogDensity = 0.02f;
    int   shadowMapSize = 2048;                   // 1024 / 2048 / 4096
    // Local lights: point lights and spot lights (a spot light is a point light with a cone)
    int   pointCount = 0;
    vec3  pointPos[MaxPointLights];
    vec3  pointColor[MaxPointLights];
    float pointRange[MaxPointLights];
    vec3  pointDir[MaxPointLights];       // spot: the way it shines
    vec2  pointCone[MaxPointLights];      // spot: cos(outer half-angle), cos(inner half-angle); point: (-2, -1) = no cone
};

struct RenderContext {
    const RenderView&       view;
    const LightEnvironment& lights;
};

// screen -> world for the sky and post effects. Done in double precision: with a tiny near plane
// and a far one thousands of meters away, a float inverse is noisy and the sky wobbles as the camera turns.
inline mat4 InverseViewProj(const mat4& projection, const mat4& view)
{
    return mat4(glm::inverse(glm::dmat4(projection) * glm::dmat4(view)));
}

// Sets all be_* uniforms (matrices, camera, time, lights, shadows) on a shader.
// Texture units: 0 = skin joints, 1 = shadow map, 2+ = material textures.
void ApplyEngineUniforms(Shader* shader, const RenderContext& ctx, const mat4& model);
// Fills the BrickFrame buffer (camera, lights, fog, shadows) once per view - SceneRenderer calls it
void UploadFrameBlock(const RenderContext& ctx);
void ReleaseFrameBlock();
// Counts SceneRenderer::Render calls: lets materials skip work they already did in this render
unsigned int RenderPassIndex();
void         NextRenderPass();

// The brick selected in the editor (null in a built game): effects such as the Particle System
// preview in the Scene view while they're selected, like Unity.
class Brick;
const Brick* EditorSelection();
void         SetEditorSelection(const Brick* b);

// Depth-only shaders for drawing into the shadow map (skinned = with bones)
Shader* ShadowCasterShader(bool skinned);
void    ReleaseShadowCasterShaders();
const int kFirstMaterialTextureUnit = 2;

// Ray vs mesh triangles (world space). distance = how far along the ray.
bool RaycastMesh(const Mesh* mesh, const mat4& world, const Ray& worldRay, float& distance);

// ---- Interfaces --------------------------------------------------------------
struct ShadowContext {
    mat4 lightViewProj { 1.0f };
};

class IRenderable {
public:
    virtual ~IRenderable();
    virtual void Render(const RenderContext& ctx) = 0;
    // Draw depth only, for shadows (use ShadowCasterShader + be_LightViewProj / be_Model)
    virtual void RenderShadow(const ShadowContext&) {}
    // Transparent things are drawn after opaque ones, sorted by layer, then far-to-near
    virtual bool IsTransparent() const { return false; }
    virtual int  TransparencyLayer() const { return 0; }
    // Opaque things with the same key are drawn one after another (same shader + material)
    virtual uint64_t SortKey() const { return 0; }
    // A box around everything it draws, in world space: things outside the camera's view (or the sun's
    // shadow area) aren't drawn at all. false = unknown: always drawn.
    virtual bool WorldBounds(vec3& min, vec3& max) const { (void)min; (void)max; return false; }
};

// Helpers for WorldBounds and culling
void TransformBounds(const mat4& m, const vec3& localMin, const vec3& localMax, vec3& worldMin, vec3& worldMax);
struct Frustum {
    vec4 planes[6];                          // ax + by + cz + d >= 0 inside
    static Frustum FromMatrix(const mat4& viewProj);
    bool Intersects(const vec3& min, const vec3& max) const;   // false = the box is certainly outside
};

class ILightSource {
public:
    virtual ~ILightSource();
    virtual void AddToLighting(LightEnvironment& env) = 0;
};

struct CameraView {
    mat4 view { 1.0f };
    mat4 projection { 1.0f };
    vec3 position { 0.0f };
    vec4 clearColor { 0.19f, 0.30f, 0.47f, 1.0f };
    bool drawSky = true;      // false = clear with clearColor
};

class ICameraSource {
public:
    virtual ~ICameraSource();
    virtual CameraView GetCameraView(float aspect) const = 0;
    virtual int CameraDepth() const = 0;             // highest depth wins the Game view
    virtual std::string StreamTarget() const { return {}; }   // a .stex: renders there instead of the Game view
    virtual int   ResolutionWidth() const  { return 0; }      // 0 = size of the view / stream file
    virtual int   ResolutionHeight() const { return 0; }
    virtual float FrameRate() const        { return 0.0f; }   // renders per second, 0 = every frame
};

class Scene;
// A component that renders the scene by itself once per frame, after the scene updated (the VR Rig draws each
// eye for the headset). SceneRenderer::RenderStreamCameras calls it, so every host (editor Play mode, built games)
// runs it at the same point of the frame.
class IFrameRenderer {
public:
    virtual ~IFrameRenderer();
    virtual void RenderFrame(const Scene& scene, double time, bool playing) = 0;
};

// ---- Scene environment (Scene Settings): sky, ambient, fog, baking ----
struct SkyContext {
    mat4  inverseViewProj { 1.0f };  // screen -> world direction
    vec3  cameraPosition { 0.0f };
    vec3  sunDirection { 0.0f, -1.0f, 0.0f };
    vec3  sunColor { 1.0f };
    float time = 0.0f;
};
// Sets be_InverseViewProj, be_CameraPos, be_SunDir, be_SunColor, be_Time on a sky shader
void ApplySkyUniforms(Shader* shader, const SkyContext& ctx);
// Draws one triangle covering the screen (vertex shader uses gl_VertexID, no mesh)
void DrawFullscreenTriangle();

// ---- Post-processing ------------------------------------------------------------------
// Temporary images for post effects. Taken from a pool: valid until the next frame.
struct PostTarget {
    unsigned int fbo = 0, texture = 0;
    int width = 0, height = 0;
};
namespace PostFX {
    PostTarget Acquire(int width, int height, bool hdr = false);   // a free image of that size
    void       Bind(const PostTarget& t);                          // draw into it (sets the viewport)
    void       BindTexture(int unit, unsigned int texture, bool linear = true);
    void       BeginRun();                                          // (renderer) all images free again
    void       ReleaseAll();                                        // frees the pool (engine shutdown)
}

struct PostProcessContext {
    unsigned int sceneColor = 0;      // the rendered picture (already tone-mapped, 0..1)
    unsigned int sceneDepth = 0;      // its depth buffer (0..1, non-linear)
    int   width = 0, height = 0;
    mat4  view { 1.0f }, projection { 1.0f };
    mat4  previousViewProj { 1.0f };  // last frame's (camera motion blur); same as now on the first frame
    vec3  cameraPosition { 0.0f };
    float time = 0.0f;
};

class IEnvironmentSource {
public:
    virtual ~IEnvironmentSource();
    // Called after all lights were collected: set ambient, fog, shadow quality...
    virtual void ApplyEnvironment(LightEnvironment& env) = 0;
    virtual bool HasSky() const = 0;
    virtual vec4 BackgroundColor() const { return vec4(0.19f, 0.30f, 0.47f, 1.0f); }   // used when there's no sky
    virtual void RenderSky(const SkyContext& ctx) = 0;     // draw with DrawFullscreenTriangle()
    // Baking: return true to ask the renderer to sample the sky; it then calls OnBaked
    virtual bool WantsBake() const { return false; }
    virtual void OnBaked(const vec3& /*sky*/, const vec3& /*equator*/, const vec3& /*ground*/) {}
    // Post-processing: draw the effects into PostFX targets and return the last one in `result`
    // (false = nothing changed). The renderer copies it back into the view.
    virtual bool WantsPostProcess() const { return false; }
    virtual bool RenderPostProcess(const PostProcessContext& /*ctx*/, PostTarget& /*result*/) { return false; }
};

class IPickable {
public:
    virtual ~IPickable();
    virtual bool Raycast(const Ray& worldRay, float& distance) const = 0;
};

class IGizmoSource {
public:
    virtual ~IGizmoSource();
    virtual void DrawGizmos(bool selected) = 0;   // use DebugDraw
};

// ---- Window Popup: a second desktop window (Plugins/Windows/WindowPopup) -------
// The component says what it wants; the host (the editor, later a built game) opens the
// real window, plays the popup's scene next to the main one, draws it and feeds it the mouse.
class Scene;
struct PopupWindowDesc {
    std::string scenePath;        // .scene played inside the window ("" = the same scene as the component)
    uint64_t    cameraBrick = 0;  // same-scene popups: the camera to show (0 = the main camera)
    std::string title = "Window";
    int   width = 640, height = 480;
    bool  resizable = true;
    bool  alwaysOnTop = false;
    bool  canClose = true;        // the window's X button closes it
    bool  showUI = true;          // draw the popup scene's screen UI layers
};
class IWindowPopup {
public:
    virtual ~IWindowPopup();
    virtual PopupWindowDesc PopupDesc() const = 0;
    virtual bool WantsOpen() const = 0;                     // the host opens / closes the window to match
    // The host reports what happened. popupScene = the scene playing in the window
    // (the component's own scene for a same-scene popup), null when it closed.
    virtual void OnPopupState(bool open, Scene* popupScene) = 0;
};

} // namespace BE
