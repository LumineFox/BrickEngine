// =============================================================================
//  UILayer.h  -  The UI Layer system: menus, HUDs, buttons, health bars.
//
//  UI is its own object system, separate from bricks, so it never clutters the
//  Foundation Explorer. Every scene has a UIDocument (scene.UI()) holding layers:
//
//      UI Layer "HUD"              Space: Screen  (drawn over the Game view)
//        Panel "TopBar"
//          Text "Score"
//          Button "Pause"
//      UI Layer "Shop Sign"        Space: World   (a flat panel in the 3D scene)
//        Image "Logo"
//
//  Edit it in the editor's "UI Layers" tab (next to the Foundation Explorer); the
//  Inspector shows the selected layer / element. Scripts reach elements by path:
//      C++:  UI::SetText(UI::Find("HUD/TopBar/Score"), "Score: 10");
//      Lua:  UI.SetText("HUD/TopBar/Score", "Score: 10")
//
//  Coordinates are canvas pixels with y DOWN (0,0 = top-left). An element sits at
//  an anchor of its parent (corner, edge, center, or stretched to fill it); its
//  Position moves it away from that anchor point.
//
//  This file holds the data, layout and click handling only - no drawing code.
//  The editor draws it (Editor/UIRenderer.cpp).
// =============================================================================
#pragma once
#include "Core/Math.h"
#include "Core/Reflect.h"
#include "Core/JsonReflect.h"
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

namespace BE {

class Scene;
class Brick;

enum class UIType   { Panel = 0, Text, Image, Button, Toggle, Slider };
enum class UIAnchor { TopLeft = 0, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight, Stretch };
enum class UIAlign  { Left = 0, Center, Right };
enum class UISpace  { Screen = 0, World };
enum class UIEvent  { Click = 0, ValueChanged };

const char* UITypeName(UIType t);              // "Button"

struct UIRect {
    vec2 min { 0.0f }, max { 0.0f };
    vec2 Size() const   { return max - min; }
    vec2 Center() const { return (min + max) * 0.5f; }
    bool Contains(const vec2& p) const { return p.x >= min.x && p.y >= min.y && p.x <= max.x && p.y <= max.y; }
};

class UIElement {
public:
    uint64_t    id = 0;
    std::string name = "Element";
    int  type = (int)UIType::Panel;
    bool visible = true;

    // ---- Layout (canvas pixels, y down) ----
    int  anchor = (int)UIAnchor::Center;
    vec2 position { 0.0f };                    // offset from the anchor point
    vec2 size { 200.0f, 60.0f };
    vec4 margins { 0.0f };                     // Stretch: left, top, right, bottom

    // ---- Look ----
    vec4  color { 0.15f, 0.16f, 0.19f, 0.92f };   // background (Panel / Button / Toggle box / Slider track), tint (Image)
    float cornerRadius = 6.0f;
    float borderWidth = 0.0f;
    vec4  borderColor { 1.0f, 1.0f, 1.0f, 0.6f };
    std::string image;                         // image file or .stex (camera stream / video)
    bool  preserveAspect = false;

    // ---- Text (Text, Button, Toggle) ----
    std::string text;
    float fontSize = 24.0f;
    vec4  textColor { 1.0f };
    int   align = (int)UIAlign::Center;

    // ---- Interaction (Button, Toggle, Slider) ----
    bool  interactable = true;
    bool  blocksClicks = true;                 // clicks on it don't reach the things behind it
    vec4  hoverColor   { 0.24f, 0.26f, 0.31f, 0.95f };
    vec4  pressedColor { 0.10f, 0.11f, 0.13f, 1.0f };
    vec4  accentColor  { 0.30f, 0.62f, 1.0f, 1.0f };   // Toggle check, Slider fill
    vec4  handleColor  { 1.0f };                         // Slider handle
    bool  isOn = false;                                  // Toggle
    float minValue = 0.0f, maxValue = 1.0f, value = 0.5f; // Slider
    bool  wholeNumbers = false;
    // Inspector events: call a function in a Lua script on this brick (with the element's name)
    uint64_t    eventBrick = 0;
    std::string eventFunction;

    // ---- Runtime (not saved) ----
    UIRect rect;                               // where layout put it (canvas pixels)
    bool   hovered = false, pressed = false;

    UIElement* parent = nullptr;               // null = at the top of its layer
    std::vector<std::unique_ptr<UIElement>> children;

    UIType Type() const { return (UIType)type; }
    bool   IsInteractive() const { return type == (int)UIType::Button || type == (int)UIType::Toggle || type == (int)UIType::Slider; }
    bool   HasText() const { return type == (int)UIType::Text || type == (int)UIType::Button || type == (int)UIType::Toggle; }
    void   ApplyTypeDefaults();                // a fresh element of its type: size, colors, text
    float  Normalized() const;                 // slider value 0..1
    void   SetValue(float v);                  // clamps (and rounds for Whole Numbers)

    // Inspector + saving + scripts (UI::GetField) all go through this
    void Reflect(Reflector& r);
};

class UILayer {
public:
    uint64_t    id = 0;
    std::string name = "UI Layer";
    int  space = (int)UISpace::Screen;
    bool visible = true;
    int  sortOrder = 0;                        // screen layers: higher = drawn on top (and clicked first)

    // Screen space
    int  scaleMode = 1;                        // 0 = constant pixel size, 1 = scale with screen size
    vec2 referenceResolution { 1920.0f, 1080.0f };

    // World space: a flat canvas in the 3D scene
    vec2  canvasSize { 800.0f, 450.0f };       // pixels
    float pixelsPerUnit = 200.0f;              // 800 px wide = 4 meters
    vec3  position { 0.0f, 2.0f, 0.0f };
    vec3  rotation { 0.0f };                   // degrees
    uint64_t followBrick = 0;                  // position is relative to this brick (health bars)
    bool  faceCamera = false;                  // always turns toward the camera (billboard)
    bool  drawOnTop = false;                   // not hidden behind 3D objects
    float textureQuality = 1.5f;               // texture resolution = canvas size * this
    bool  clickable = true;                    // the mouse can click its buttons (through the Game view)

    std::vector<std::unique_ptr<UIElement>> elements;

    bool IsWorld() const { return space == (int)UISpace::World; }
    // Screen: the canvas for a view of this size (pixels) and the scale from canvas to view pixels
    float ScreenScale(const vec2& viewSize) const;
    // World: canvas pixel (x, y, 0) -> world. cameraPos is used by Face Camera.
    mat4  CanvasToWorld(const Scene& scene, const vec3& cameraPos) const;
    // Ray (world) -> canvas pixel on this layer. False if it misses / points away.
    bool  RayToCanvas(const Scene& scene, const vec3& cameraPos, const Ray& ray, vec2& canvasPoint, float& distance) const;

    void Layout(const vec2& canvas);           // fills every element's rect
    void Reflect(Reflector& r);
};

// Where the mouse is, for one layer (the editor works this out per frame)
struct UILayerPointer {
    UILayer* layer = nullptr;
    vec2     point { 0.0f };                   // canvas pixels
    float    distance = 0.0f;                  // world layers: how far along the mouse ray
};

class UIDocument {
public:
    std::vector<std::unique_ptr<UILayer>> layers;

    UILayer*   AddLayer(const std::string& name, UISpace space = UISpace::Screen);
    void       RemoveLayer(UILayer* layer);
    UIElement* AddElement(UILayer* layer, UIElement* parent, UIType type, const std::string& name = "");
    void       RemoveElement(UIElement* e);
    // Moves an element under a new parent (null = top of the layer), before `before` (null = at the end)
    bool       MoveElement(UIElement* e, UILayer* toLayer, UIElement* newParent, UIElement* before = nullptr);
    UIElement* Duplicate(UIElement* e);
    UILayer*   DuplicateLayer(UILayer* layer);
    void       Clear();
    bool       Empty() const { return layers.empty(); }

    UILayer*   FindLayer(const std::string& name) const;
    UILayer*   FindLayer(uint64_t id) const;
    UIElement* Find(const std::string& path) const;          // "HUD/TopBar/Score" (first part = layer)
    UIElement* FindElement(uint64_t id, UILayer** layerOut = nullptr) const;
    UILayer*   LayerOf(const UIElement* e) const;
    std::string PathOf(const UIElement* e) const;
    std::vector<std::unique_ptr<UIElement>>& SiblingsOf(UIElement* e);
    // Layers in the order they're drawn: screen layers by Sort Order (world layers aren't included)
    std::vector<UILayer*> ScreenLayersInDrawOrder() const;

    // Topmost element at a canvas point (visible ones; interactiveOnly = only things that react to clicks)
    UIElement* HitTest(UILayer* layer, const vec2& point, bool interactiveOnly) const;

    // ---- Play mode: the mouse ----
    // pointers: where the mouse is on each layer it touches. Fires Click / ValueChanged events.
    void UpdatePointer(const std::vector<UILayerPointer>& pointers, bool mouseDown);
    void ReleasePointer();                                    // mouse left the Game view, or Stop
    bool PointerOverUI() const { return m_pointerOverUI; }   // a script can ignore game clicks then

    Json Save() const;
    void Load(const Json& j);                                 // clears first

private:
    UIElement* m_hovered = nullptr;
    UIElement* m_pressed = nullptr;
    bool m_wasDown = false;
    bool m_pointerOverUI = false;
};

// Events go to a handler set by the scripting side (Brickgamelibs): C++ callbacks, Lua callbacks,
// and the element's Event Brick + Event Function.
namespace UIEvents {
    using Handler = void (*)(UIElement* element, UIEvent event);
    void SetHandler(Handler h);                  // null = none
    void Fire(UIElement* element, UIEvent event);
}

} // namespace BE
