#include "Scene/UILayer.h"
#include "Core/Log.h"
#include "Scene/Scene.h"
#include "Scene/Brick.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace BE {

const char* UITypeName(UIType t)
{
    switch (t) {
        case UIType::Panel: return "Panel";   case UIType::Text: return "Text";
        case UIType::Image: return "Image";   case UIType::Button: return "Button";
        case UIType::Toggle: return "Toggle"; case UIType::Slider: return "Slider";
    }
    return "Element";
}

// =============================== UIElement ===================================
void UIElement::ApplyTypeDefaults()
{
    switch (Type()) {
        case UIType::Panel:
            size = vec2(400, 300); color = vec4(0.12f, 0.13f, 0.16f, 0.85f); cornerRadius = 8.0f; text.clear(); break;
        case UIType::Text:
            size = vec2(300, 50); color = vec4(0.0f); cornerRadius = 0.0f; text = "New Text"; fontSize = 28.0f;
            blocksClicks = false; break;
        case UIType::Image:
            size = vec2(128, 128); color = vec4(1.0f); cornerRadius = 0.0f; text.clear(); break;
        case UIType::Button:
            size = vec2(220, 60); color = vec4(0.18f, 0.20f, 0.24f, 0.95f); cornerRadius = 8.0f; text = "Button"; fontSize = 24.0f; break;
        case UIType::Toggle:
            size = vec2(220, 40); color = vec4(0.18f, 0.20f, 0.24f, 1.0f); cornerRadius = 5.0f; text = "Toggle"; fontSize = 22.0f;
            align = (int)UIAlign::Left; break;
        case UIType::Slider:
            size = vec2(300, 30); color = vec4(0.18f, 0.20f, 0.24f, 1.0f); cornerRadius = 6.0f; text.clear(); break;
    }
}

float UIElement::Normalized() const
{
    float range = maxValue - minValue;
    return range != 0.0f ? std::clamp((value - minValue) / range, 0.0f, 1.0f) : 0.0f;
}

void UIElement::SetValue(float v)
{
    float lo = std::min(minValue, maxValue), hi = std::max(minValue, maxValue);
    v = std::clamp(v, lo, hi);
    if (wholeNumbers) v = std::round(v);
    value = v;
}

void UIElement::Reflect(Reflector& r)
{
    const bool all = r.IsLoading() || r.IsSaving();      // the Inspector shows only what this type uses
    const UIType t = Type();
    r.Enum("Type", type, { "Panel", "Text", "Image", "Button", "Toggle", "Slider" });
    r.Field("Visible", visible);

    r.Header("Layout");
    r.Enum("Anchor", anchor, { "Top Left", "Top", "Top Right", "Left", "Center", "Right",
                               "Bottom Left", "Bottom", "Bottom Right", "Stretch (fill the parent)" });
    if (anchor == (int)UIAnchor::Stretch || all)
        r.Field("Margins", margins, Tooltip("Stretch: space to the parent's left, top, right, bottom edge (pixels)"));
    if (anchor != (int)UIAnchor::Stretch || all) {
        r.Field("Position", position, Tooltip("Pixels from the anchor point (y goes down)"));
        r.Field("Size", size);
    }

    r.Header("Look");
    if (t != UIType::Text || all)
        r.Field("Color", color, FieldOptions{ 0, 0, 0.05f, true, false,
                t == UIType::Image ? "Tint (white = the picture as it is)" : "Background" });
    if (t == UIType::Text || all) r.Field("Background", color, AsColor());
    if (t != UIType::Text || all) {
        r.Field("Corner Radius", cornerRadius, Range(0.0f, 100.0f));
        r.Field("Border Width", borderWidth, Range(0.0f, 20.0f));
        if (borderWidth > 0.0f || all) r.Field("Border Color", borderColor, AsColor());
    }
    if (t == UIType::Image || t == UIType::Panel || t == UIType::Button || all) {
        r.Asset("Image", image, ".png;.jpg;.jpeg;.tga;.bmp;.psd;.gif;.hdr;.stex");
        if (!image.empty() || all) r.Field("Preserve Aspect", preserveAspect);
    }

    if (HasText() || all) {
        r.Header("Text");
        r.Field("Text", text);
        r.Field("Font Size", fontSize, Range(4.0f, 200.0f));
        r.Field("Text Color", textColor, AsColor());
        r.Enum("Align", align, { "Left", "Center", "Right" });
    }

    if (IsInteractive() || all) {
        r.Header("Interaction");
        r.Field("Interactable", interactable);
        r.Field("Hover Color", hoverColor, AsColor());
        r.Field("Pressed Color", pressedColor, AsColor());
    }
    if (t == UIType::Toggle || all) {
        r.Field("On", isOn);
        r.Field("Check Color", accentColor, AsColor());
    }
    if (t == UIType::Slider || all) {
        r.Field("Min", minValue);
        r.Field("Max", maxValue);
        r.Field("Value", value);
        r.Field("Whole Numbers", wholeNumbers);
        r.Field("Fill Color", accentColor, AsColor());
        r.Field("Handle Color", handleColor, AsColor());
    }
    if (!IsInteractive() || all)
        r.Field("Blocks Clicks", blocksClicks, Tooltip("Clicks on it don't reach buttons behind it (or the game: UI::IsPointerOverUI)"));
    if (IsInteractive() || all) {
        r.Header("Event");
        r.BrickRef("Event Brick", eventBrick);
        r.Field("Event Function", eventFunction,
                Tooltip(t == UIType::Button ? "A function in a Lua script on that brick, called on click: function OnPlay(name) ... end"
                                            : "A function in a Lua script on that brick, called when the value changes: function OnVolume(name, value) ... end"));
    }
    if (r.IsLoading()) SetValue(value);
}

// ================================ UILayer ====================================
float UILayer::ScreenScale(const vec2& view) const
{
    if (scaleMode == 0 || referenceResolution.x <= 0.0f || referenceResolution.y <= 0.0f) return 1.0f;
    float s = std::min(view.x / referenceResolution.x, view.y / referenceResolution.y);
    return s > 0.0f ? s : 1.0f;
}

mat4 UILayer::CanvasToWorld(const Scene& scene, const vec3& cameraPos) const
{
    vec3 center = position;
    if (followBrick)
        if (const Brick* b = scene.Find(followBrick)) center += b->WorldPosition();
    mat4 rot;
    if (faceCamera) {
        vec3 toCam = cameraPos - center;
        if (glm::length(toCam) < 1e-4f) toCam = vec3(0, 0, 1);
        toCam = glm::normalize(toCam);
        vec3 up(0, 1, 0);
        if (std::fabs(glm::dot(up, toCam)) > 0.999f) up = vec3(0, 0, 1);
        vec3 right = glm::normalize(glm::cross(up, toCam));
        vec3 realUp = glm::cross(toCam, right);
        rot = mat4(vec4(right, 0), vec4(realUp, 0), vec4(toCam, 0), vec4(0, 0, 0, 1));   // canvas faces +Z = the camera
    } else {
        rot = glm::toMat4(EulerToQuat(rotation));
    }
    float ppu = pixelsPerUnit > 0.0f ? pixelsPerUnit : 100.0f;
    // canvas pixel -> meters around the center: x right, y up (canvas y goes down)
    mat4 canvas = glm::scale(mat4(1.0f), vec3(1.0f / ppu, -1.0f / ppu, 1.0f)) *
                  glm::translate(mat4(1.0f), vec3(-canvasSize.x * 0.5f, -canvasSize.y * 0.5f, 0.0f));
    return glm::translate(mat4(1.0f), center) * rot * canvas;
}

bool UILayer::RayToCanvas(const Scene& scene, const vec3& cameraPos, const Ray& ray, vec2& p, float& distance) const
{
    mat4 inv = glm::inverse(CanvasToWorld(scene, cameraPos));
    vec3 o = vec3(inv * vec4(ray.origin, 1.0f));
    vec3 d = vec3(inv * vec4(ray.direction, 0.0f));
    if (std::fabs(d.z) < 1e-8f) return false;
    float t = -o.z / d.z;                                   // the same t in world space (affine map)
    if (t <= 0.0f) return false;
    vec3 hit = o + d * t;
    p = vec2(hit.x, hit.y);
    distance = t * glm::length(ray.direction);
    return p.x >= 0.0f && p.y >= 0.0f && p.x <= canvasSize.x && p.y <= canvasSize.y;
}

static void LayoutElement(UIElement& e, const UIRect& parent)
{
    if (e.anchor == (int)UIAnchor::Stretch) {
        e.rect.min = parent.min + vec2(e.margins.x, e.margins.y);
        e.rect.max = parent.max - vec2(e.margins.z, e.margins.w);
    } else {
        static const vec2 kAnchor[9] = { {0, 0}, {0.5f, 0}, {1, 0}, {0, 0.5f}, {0.5f, 0.5f}, {1, 0.5f}, {0, 1}, {0.5f, 1}, {1, 1} };
        vec2 a = kAnchor[std::clamp(e.anchor, 0, 8)];
        vec2 point = parent.min + a * parent.Size();
        e.rect.min = point + e.position - a * e.size;       // the element's own matching point sits on the anchor
        e.rect.max = e.rect.min + e.size;
    }
    for (auto& c : e.children) LayoutElement(*c, e.rect);
}

void UILayer::Layout(const vec2& canvas)
{
    UIRect root{ vec2(0.0f), canvas };
    for (auto& e : elements) LayoutElement(*e, root);
}

void UILayer::Reflect(Reflector& r)
{
    const bool all = r.IsLoading() || r.IsSaving();
    r.Enum("Space", space, { "Screen (over the Game view)", "World (a panel in the 3D scene)" });
    r.Field("Visible", visible);
    if (!IsWorld() || all) {
        r.Field("Sort Order", sortOrder, Tooltip("Higher = drawn on top of other screen layers"));
        r.Enum("Scale Mode", scaleMode, { "Constant Pixel Size", "Scale With Screen Size" });
        if (scaleMode == 1 || all)
            r.Field("Reference Resolution", referenceResolution, Tooltip("The screen size you design for; bigger/smaller screens scale the UI to match"));
    }
    if (IsWorld() || all) {
        r.Field("Canvas Size", canvasSize, Tooltip("Pixels"));
        r.Field("Pixels Per Unit", pixelsPerUnit, Tooltip("How many canvas pixels make 1 meter"));
        r.Field("Position", position, Tooltip("World position of the canvas center (relative to Follow Brick if set)"));
        r.Field("Rotation", rotation);
        r.BrickRef("Follow Brick", followBrick);
        r.Field("Face Camera", faceCamera, Tooltip("Always turn toward the camera (name tags, health bars)"));
        r.Field("Draw On Top", drawOnTop, Tooltip("Never hidden behind 3D objects"));
        r.Field("Clickable", clickable, Tooltip("Its buttons can be clicked with the mouse (aim at it in the Game view)"));
        r.Field("Texture Quality", textureQuality, Range(0.25f, 4.0f));
    }
    if (r.IsLoading()) {
        if (canvasSize.x < 1) canvasSize.x = 1;
        if (canvasSize.y < 1) canvasSize.y = 1;
    }
}

// ================================ UIDocument =================================
static void Visit(std::vector<std::unique_ptr<UIElement>>& list, const std::function<void(UIElement&)>& fn)
{
    for (auto& e : list) { fn(*e); Visit(e->children, fn); }
}

UILayer* UIDocument::AddLayer(const std::string& name, UISpace space)
{
    auto l = std::make_unique<UILayer>();
    l->id = Scene::NewId();
    l->name = name;
    l->space = (int)space;
    int top = 0;
    for (auto& o : layers) top = std::max(top, o->sortOrder + 1);
    l->sortOrder = top;
    layers.push_back(std::move(l));
    return layers.back().get();
}

void UIDocument::RemoveLayer(UILayer* layer)
{
    if (m_hovered && LayerOf(m_hovered) == layer) m_hovered = nullptr;
    if (m_pressed && LayerOf(m_pressed) == layer) m_pressed = nullptr;
    layers.erase(std::remove_if(layers.begin(), layers.end(), [&](auto& l) { return l.get() == layer; }), layers.end());
}

UIElement* UIDocument::AddElement(UILayer* layer, UIElement* parent, UIType type, const std::string& name)
{
    if (!layer) return nullptr;
    auto e = std::make_unique<UIElement>();
    e->id = Scene::NewId();
    e->type = (int)type;
    e->ApplyTypeDefaults();
    e->name = name.empty() ? UITypeName(type) : name;
    e->parent = parent;
    auto& list = parent ? parent->children : layer->elements;
    list.push_back(std::move(e));
    return list.back().get();
}

static bool IsInside(const UIElement* e, const UIElement* maybeAncestor)
{
    for (const UIElement* p = e; p; p = p->parent) if (p == maybeAncestor) return true;
    return false;
}

void UIDocument::RemoveElement(UIElement* e)
{
    if (!e) return;
    if (m_hovered && IsInside(m_hovered, e)) m_hovered = nullptr;
    if (m_pressed && IsInside(m_pressed, e)) m_pressed = nullptr;
    auto& list = SiblingsOf(e);
    list.erase(std::remove_if(list.begin(), list.end(), [&](auto& x) { return x.get() == e; }), list.end());
}

std::vector<std::unique_ptr<UIElement>>& UIDocument::SiblingsOf(UIElement* e)
{
    if (e->parent) return e->parent->children;
    UILayer* l = LayerOf(e);
    static std::vector<std::unique_ptr<UIElement>> none;
    return l ? l->elements : none;
}

bool UIDocument::MoveElement(UIElement* e, UILayer* toLayer, UIElement* newParent, UIElement* before)
{
    if (!e || !toLayer) return false;
    if (newParent && IsInside(newParent, e)) return false;            // can't go inside itself
    if (before == e) return false;
    auto& from = SiblingsOf(e);
    auto it = std::find_if(from.begin(), from.end(), [&](auto& x) { return x.get() == e; });
    if (it == from.end()) return false;
    std::unique_ptr<UIElement> owned = std::move(*it);
    from.erase(it);
    auto& to = newParent ? newParent->children : toLayer->elements;
    auto pos = std::find_if(to.begin(), to.end(), [&](auto& x) { return x.get() == before; });
    owned->parent = newParent;
    to.insert(pos, std::move(owned));
    return true;
}

static std::unique_ptr<UIElement> CloneElement(const UIElement& src, UIElement* parent)
{
    auto e = std::make_unique<UIElement>();
    Json data;
    JsonWriter w(data);
    const_cast<UIElement&>(src).Reflect(w);
    JsonReader rd(data);
    e->Reflect(rd);
    e->id = Scene::NewId();
    e->name = src.name;
    e->parent = parent;
    for (auto& c : src.children) e->children.push_back(CloneElement(*c, e.get()));
    return e;
}

UIElement* UIDocument::Duplicate(UIElement* e)
{
    if (!e) return nullptr;
    auto& list = SiblingsOf(e);
    auto it = std::find_if(list.begin(), list.end(), [&](auto& x) { return x.get() == e; });
    if (it == list.end()) return nullptr;
    auto copy = CloneElement(*e, e->parent);
    copy->name = e->name + " (copy)";
    UIElement* raw = copy.get();
    list.insert(it + 1, std::move(copy));
    return raw;
}

UILayer* UIDocument::DuplicateLayer(UILayer* layer)
{
    if (!layer) return nullptr;
    auto l = std::make_unique<UILayer>();
    Json data;
    JsonWriter w(data);
    layer->Reflect(w);
    JsonReader rd(data);
    l->Reflect(rd);
    l->id = Scene::NewId();
    l->name = layer->name + " (copy)";
    for (auto& e : layer->elements) l->elements.push_back(CloneElement(*e, nullptr));
    auto it = std::find_if(layers.begin(), layers.end(), [&](auto& x) { return x.get() == layer; });
    UILayer* raw = l.get();
    layers.insert(it == layers.end() ? it : it + 1, std::move(l));
    return raw;
}

void UIDocument::Clear()
{
    layers.clear();
    m_hovered = m_pressed = nullptr;
    m_wasDown = false;
    m_pointerOverUI = false;
}

UILayer* UIDocument::FindLayer(const std::string& name) const
{
    for (auto& l : layers) if (l->name == name) return l.get();
    return nullptr;
}

UILayer* UIDocument::FindLayer(uint64_t id) const
{
    for (auto& l : layers) if (l->id == id) return l.get();
    return nullptr;
}

UIElement* UIDocument::Find(const std::string& path) const
{
    size_t slash = path.find('/');
    UILayer* layer = FindLayer(path.substr(0, slash));
    if (!layer || slash == std::string::npos) return nullptr;
    const std::vector<std::unique_ptr<UIElement>>* list = &layer->elements;
    UIElement* found = nullptr;
    size_t start = slash + 1;
    while (start <= path.size()) {
        size_t end = path.find('/', start);
        std::string part = path.substr(start, end == std::string::npos ? std::string::npos : end - start);
        found = nullptr;
        for (auto& e : *list) if (e->name == part) { found = e.get(); break; }
        if (!found) return nullptr;
        if (end == std::string::npos) break;
        list = &found->children;
        start = end + 1;
    }
    return found;
}

UIElement* UIDocument::FindElement(uint64_t id, UILayer** layerOut) const
{
    if (!id) return nullptr;
    for (auto& l : layers) {
        UIElement* hit = nullptr;
        Visit(l->elements, [&](UIElement& e) { if (!hit && e.id == id) hit = &e; });
        if (hit) { if (layerOut) *layerOut = l.get(); return hit; }
    }
    return nullptr;
}

UILayer* UIDocument::LayerOf(const UIElement* e) const
{
    if (!e) return nullptr;
    const UIElement* top = e;
    while (top->parent) top = top->parent;
    for (auto& l : layers)
        for (auto& x : l->elements) if (x.get() == top) return l.get();
    return nullptr;
}

std::string UIDocument::PathOf(const UIElement* e) const
{
    if (!e) return {};
    std::string p = e->name;
    for (const UIElement* q = e->parent; q; q = q->parent) p = q->name + "/" + p;
    UILayer* l = LayerOf(e);
    return (l ? l->name : std::string("?")) + "/" + p;
}

std::vector<UILayer*> UIDocument::ScreenLayersInDrawOrder() const
{
    std::vector<UILayer*> out;
    for (auto& l : layers) if (!l->IsWorld()) out.push_back(l.get());
    std::stable_sort(out.begin(), out.end(), [](UILayer* a, UILayer* b) { return a->sortOrder < b->sortOrder; });
    return out;
}

// Children are drawn after (on top of) their parent, later siblings on top of earlier ones:
// so the topmost hit is found by walking backwards, children first.
static UIElement* HitList(const std::vector<std::unique_ptr<UIElement>>& list, const vec2& p, bool interactiveOnly)
{
    for (auto it = list.rbegin(); it != list.rend(); ++it) {
        UIElement* e = it->get();
        if (!e->visible) continue;
        if (UIElement* c = HitList(e->children, p, interactiveOnly)) return c;
        if (!e->rect.Contains(p)) continue;
        if (!interactiveOnly) return e;
        if (e->IsInteractive() || e->blocksClicks) return e;   // a blocking panel stops the search
    }
    return nullptr;
}

UIElement* UIDocument::HitTest(UILayer* layer, const vec2& p, bool interactiveOnly) const
{
    if (!layer || !layer->visible) return nullptr;
    return HitList(layer->elements, p, interactiveOnly);
}

static void SetSliderFromPoint(UIElement* e, const vec2& p)
{
    float w = e->rect.Size().x;
    float t = w > 0.0f ? std::clamp((p.x - e->rect.min.x) / w, 0.0f, 1.0f) : 0.0f;
    float before = e->value;
    e->SetValue(e->minValue + t * (e->maxValue - e->minValue));
    if (e->value != before) UIEvents::Fire(e, UIEvent::ValueChanged);
}

void UIDocument::UpdatePointer(const std::vector<UILayerPointer>& pointersIn, bool down)
{
    // Screen layers first (top sort order first), then world layers (nearest first)
    std::vector<UILayerPointer> pointers = pointersIn;
    std::stable_sort(pointers.begin(), pointers.end(), [](const UILayerPointer& a, const UILayerPointer& b) {
        bool wa = a.layer->IsWorld(), wb = b.layer->IsWorld();
        if (wa != wb) return !wa;
        if (!wa) return a.layer->sortOrder > b.layer->sortOrder;
        return a.distance < b.distance;
    });
    UIElement* hit = nullptr;
    vec2 hitPoint(0.0f);
    vec2 pressedPoint(0.0f);
    bool pressedLayerSeen = false;
    UILayer* pressedLayer = m_pressed ? LayerOf(m_pressed) : nullptr;
    for (const UILayerPointer& lp : pointers) {
        if (!lp.layer || !lp.layer->visible) continue;
        if (lp.layer == pressedLayer) { pressedPoint = lp.point; pressedLayerSeen = true; }
        if (!hit)
            if (UIElement* e = HitTest(lp.layer, lp.point, true)) { hit = e; hitPoint = lp.point; }
    }
    m_pointerOverUI = hit != nullptr;
    UIElement* target = (hit && hit->IsInteractive() && hit->interactable) ? hit : nullptr;

    if (m_hovered != target) {
        if (m_hovered) m_hovered->hovered = false;
        m_hovered = target;
        if (m_hovered) m_hovered->hovered = true;
    }

    bool pressedNow = down && !m_wasDown, releasedNow = !down && m_wasDown;
    if (pressedNow && target) {
        m_pressed = target;
        m_pressed->pressed = true;
        if (target->Type() == UIType::Slider) SetSliderFromPoint(target, hitPoint);
    }
    if (down && m_pressed && m_pressed->Type() == UIType::Slider && pressedLayerSeen && !pressedNow)
        SetSliderFromPoint(m_pressed, pressedPoint);                          // dragging the handle
    if (releasedNow && m_pressed) {
        UIElement* e = m_pressed;
        e->pressed = false;
        m_pressed = nullptr;
        if (e == target && e->interactable) {
            if (e->Type() == UIType::Toggle) { e->isOn = !e->isOn; UIEvents::Fire(e, UIEvent::ValueChanged); }
            if (e->Type() != UIType::Slider) UIEvents::Fire(e, UIEvent::Click);
        }
    }
    m_wasDown = down;
}

void UIDocument::ReleasePointer()
{
    if (m_hovered) m_hovered->hovered = false;
    if (m_pressed) m_pressed->pressed = false;
    m_hovered = m_pressed = nullptr;
    m_wasDown = false;
    m_pointerOverUI = false;
}

// ---- saving ----
static Json SaveElement(UIElement& e)
{
    Json j;
    j["id"] = e.id;
    j["name"] = e.name;
    Json data = Json::object();
    JsonWriter w(data);
    e.Reflect(w);
    j["data"] = data;
    if (!e.children.empty()) {
        Json kids = Json::array();
        for (auto& c : e.children) kids.push_back(SaveElement(*c));
        j["children"] = kids;
    }
    return j;
}

// UI elements inside UI elements: a file nesting thousands deep would overflow the stack (crash)
static const int kMaxUIDepth = 256;

static std::unique_ptr<UIElement> LoadElement(const Json& j, UIElement* parent, int depth = 0)
{
    auto e = std::make_unique<UIElement>();
    e->id = j.value("id", (uint64_t)0);
    if (!e->id) e->id = Scene::NewId();
    e->name = j.value("name", std::string("Element"));
    e->parent = parent;
    if (j.contains("data")) { JsonReader rd(j["data"]); e->Reflect(rd); }
    if (j.contains("children") && j["children"].is_array()) {
        if (depth + 1 >= kMaxUIDepth) Log::Warn("UI element '%s': more than %d levels of children - the deeper ones were left out", e->name.c_str(), kMaxUIDepth);
        else for (const Json& c : j["children"]) if (c.is_object()) e->children.push_back(LoadElement(c, e.get(), depth + 1));
    }
    return e;
}

Json UIDocument::Save() const
{
    Json arr = Json::array();
    for (auto& l : layers) {
        Json jl;
        jl["id"] = l->id;
        jl["name"] = l->name;
        Json data = Json::object();
        JsonWriter w(data);
        l->Reflect(w);
        jl["data"] = data;
        Json els = Json::array();
        for (auto& e : l->elements) els.push_back(SaveElement(*e));
        jl["elements"] = els;
        arr.push_back(jl);
    }
    return arr;
}

void UIDocument::Load(const Json& j)
{
    Clear();
    if (!j.is_array()) return;
    for (const Json& jl : j) {
        auto l = std::make_unique<UILayer>();
        l->id = jl.value("id", (uint64_t)0);
        if (!l->id) l->id = Scene::NewId();
        l->name = jl.value("name", std::string("UI Layer"));
        if (jl.contains("data")) { JsonReader rd(jl["data"]); l->Reflect(rd); }
        if (jl.contains("elements") && jl["elements"].is_array())
            for (const Json& je : jl["elements"]) l->elements.push_back(LoadElement(je, nullptr));
        layers.push_back(std::move(l));
    }
}

// ================================ events =====================================
namespace UIEvents {
    static Handler g_handler = nullptr;
    void SetHandler(Handler h) { g_handler = h; }
    void Fire(UIElement* e, UIEvent ev) { if (g_handler && e) g_handler(e, ev); }
}

} // namespace BE
