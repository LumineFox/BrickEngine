#include "Brickgamelibs/UI.h"
#include "Scene/Scene.h"
#include "Scene/Brick.h"
#include "Scripting/LuaScript.h"
#include "Core/Log.h"
#include <unordered_map>
#include <set>

namespace BE {

namespace {
    // Callbacks per element id. They live in this library, so a hot reload of Plugins drops them
    // together with their code; Play start / stop clears them too.
    struct Callbacks {
        std::vector<std::function<void()>>      click;
        std::vector<std::function<void(float)>> value;
    };
    std::unordered_map<uint64_t, Callbacks>& Registry()
    {
        static std::unordered_map<uint64_t, Callbacks> s;
        return s;
    }

    void WarnOnce(const char* func, const std::string& what)
    {
        static std::set<std::string> warned;
        std::string key = std::string(func) + ": " + what;
        if (warned.insert(key).second) Log::Warn("UI::%s", key.c_str());
    }

    UIElement* Need(UIElement* e, const char* func)
    {
        if (!e) WarnOnce(func, "the element is null (wrong path in UI::Find? or not in Play mode)");
        return e;
    }
    const UIElement* Need(const UIElement* e, const char* func) { return Need(const_cast<UIElement*>(e), func); }

    float ValueOf(const UIElement* e) { return e->Type() == UIType::Toggle ? (e->isOn ? 1.0f : 0.0f) : e->value; }

    // The Inspector's Event Brick + Event Function: a function in a Lua script on that brick
    void CallEventFunction(UIElement* e, UIEvent ev)
    {
        if (!e->eventBrick || e->eventFunction.empty()) return;
        bool wanted = e->Type() == UIType::Button ? ev == UIEvent::Click : ev == UIEvent::ValueChanged;
        if (!wanted) return;
        Scene* s = Scene::Active();
        Brick* b = s ? s->Find(e->eventBrick) : nullptr;
        if (!b) { WarnOnce("Event", "'" + e->name + "': its Event Brick is gone"); return; }
        bool called = false;
        for (auto& c : b->GetComponents())
            if (auto* ls = dynamic_cast<LuaScript*>(c.get()))
                if (ls->IsRunning() && ls->HasFunction(e->eventFunction)) {
                    std::vector<FieldValue> args{ FieldValue(e->name) };
                    if (ev == UIEvent::ValueChanged) args.push_back(FieldValue(ValueOf(e)));
                    ls->CallFunction(e->eventFunction, args);
                    called = true;
                }
        if (!called) WarnOnce("Event", "'" + e->name + "': no running Lua script on '" + b->name + "' has a function '" + e->eventFunction + "'");
    }

    void HandleEvent(UIElement* e, UIEvent ev)
    {
        auto it = Registry().find(e->id);
        if (it != Registry().end()) {
            Callbacks copy = it->second;          // a callback may add / remove callbacks
            if (ev == UIEvent::Click) for (auto& fn : copy.click) fn();
            else { float v = ValueOf(e); for (auto& fn : copy.value) fn(v); }
        }
        CallEventFunction(e, ev);
    }

    // Plugins loaded: UI events come here. Unloaded (hot reload): stop sending them.
    struct HandlerGuard {
        HandlerGuard()  { UIEvents::SetHandler(&HandleEvent); }
        ~HandlerGuard() { UIEvents::SetHandler(nullptr); }
    } s_handlerGuard;

    class UICallbackSystem : public SceneSystem {
    public:
        const char* Name() const override { return "UI callbacks"; }
        // the whole Play session (Window Popup scenes join it): reset at its first start / last stop
        void OnBeginPlay(Scene&) override { if (Scene::PlayingScenes().size() <= 1) Registry().clear(); }
        void OnEndPlay(Scene&) override   { if (Scene::PlayingScenes().size() <= 1) Registry().clear(); }
    };
}
REGISTER_SYSTEM(UICallbackSystem)

// ---- finding ----
UIDocument* UI::Document()
{
    Scene* s = Scene::Active();
    return s ? &s->UI() : nullptr;
}

UIElement* UI::Find(const std::string& path)
{
    UIDocument* d = Document();
    UIElement* e = d ? d->Find(path) : nullptr;
    if (!e) WarnOnce("Find", d ? "no element '" + path + "' (paths look like \"Layer/Element/Child\")" : "only works in Play mode");
    return e;
}

UILayer* UI::Layer(const std::string& name)
{
    UIDocument* d = Document();
    UILayer* l = d ? d->FindLayer(name) : nullptr;
    if (!l) WarnOnce("Layer", "no UI layer '" + name + "'");
    return l;
}

std::string UI::PathOf(const UIElement* e) { UIDocument* d = Document(); return (d && e) ? d->PathOf(e) : std::string(); }

// ---- layers ----
void UI::ShowLayer(const std::string& name, bool visible) { if (UILayer* l = Layer(name)) l->visible = visible; }
bool UI::IsLayerVisible(const std::string& name)          { UILayer* l = Layer(name); return l && l->visible; }

// ---- elements ----
void        UI::SetVisible(UIElement* e, bool v)              { if (Need(e, "SetVisible")) e->visible = v; }
bool        UI::IsVisible(const UIElement* e)                 { return Need(e, "IsVisible") && e->visible; }
void        UI::SetText(UIElement* e, const std::string& t)   { if (Need(e, "SetText")) e->text = t; }
std::string UI::GetText(const UIElement* e)                   { return Need(e, "GetText") ? e->text : std::string(); }
void        UI::SetColor(UIElement* e, const vec4& c)         { if (Need(e, "SetColor")) e->color = c; }
void        UI::SetTextColor(UIElement* e, const vec4& c)     { if (Need(e, "SetTextColor")) e->textColor = c; }
void        UI::SetImage(UIElement* e, const std::string& p)  { if (Need(e, "SetImage")) e->image = p; }
void        UI::SetPosition(UIElement* e, const vec2& p)      { if (Need(e, "SetPosition")) e->position = p; }
vec2        UI::GetPosition(const UIElement* e)               { return Need(e, "GetPosition") ? e->position : vec2(0.0f); }
void        UI::SetSize(UIElement* e, const vec2& s)          { if (Need(e, "SetSize")) e->size = s; }
vec2        UI::GetSize(const UIElement* e)                   { return Need(e, "GetSize") ? e->size : vec2(0.0f); }
void        UI::SetInteractable(UIElement* e, bool on)        { if (Need(e, "SetInteractable")) e->interactable = on; }

float UI::GetValue(const UIElement* e) { return Need(e, "GetValue") ? ValueOf(e) : 0.0f; }

void UI::SetValue(UIElement* e, float v, bool notify)
{
    if (!Need(e, "SetValue")) return;
    float before = ValueOf(e);
    if (e->Type() == UIType::Toggle) e->isOn = v != 0.0f;
    else e->SetValue(v);
    if (notify && ValueOf(e) != before) UIEvents::Fire(e, UIEvent::ValueChanged);
}

bool UI::IsOn(const UIElement* e)               { return Need(e, "IsOn") && e->isOn; }
void UI::SetOn(UIElement* e, bool on, bool n)   { SetValue(e, on ? 1.0f : 0.0f, n); }
bool UI::IsHovered(const UIElement* e)          { return Need(e, "IsHovered") && e->hovered; }
bool UI::IsPressed(const UIElement* e)          { return Need(e, "IsPressed") && e->pressed; }
bool UI::IsPointerOverUI()                      { UIDocument* d = Document(); return d && d->PointerOverUI(); }

// ---- events ----
void UI::AddClickCallback(uint64_t id, std::function<void()> fn)      { if (id && fn) Registry()[id].click.push_back(std::move(fn)); }
void UI::AddValueCallback(uint64_t id, std::function<void(float)> fn) { if (id && fn) Registry()[id].value.push_back(std::move(fn)); }
void UI::OnClick(UIElement* e, std::function<void()> fn)              { if (Need(e, "OnClick")) AddClickCallback(e->id, std::move(fn)); }
void UI::OnValueChanged(UIElement* e, std::function<void(float)> fn)  { if (Need(e, "OnValueChanged")) AddValueCallback(e->id, std::move(fn)); }
void UI::ClearCallbacks(UIElement* e)                                 { if (Need(e, "ClearCallbacks")) Registry().erase(e->id); }

// ---- make / remove ----
UIElement* UI::Create(const std::string& parent, UIType type, const std::string& name)
{
    UIDocument* d = Document();
    if (!d) { WarnOnce("Create", "only works in Play mode"); return nullptr; }
    UIElement* p = nullptr;
    UILayer* l = d->FindLayer(parent);
    if (!l) {
        p = d->Find(parent);
        l = p ? d->LayerOf(p) : nullptr;
    }
    if (!l) { WarnOnce("Create", "no layer or element '" + parent + "'"); return nullptr; }
    return d->AddElement(l, p, type, name);
}

void UI::Destroy(UIElement* e)
{
    UIDocument* d = Document();
    if (!Need(e, "Destroy") || !d) return;
    Registry().erase(e->id);
    d->RemoveElement(e);
}

// ---- fields ----
FieldValue UI::GetField(UIElement* e, const std::string& field)
{
    if (!Need(e, "GetField")) return FieldValue();
    return Comps::GetFieldOf([e](Reflector& r) { e->Reflect(r); }, "UI element '" + e->name + "'", field);
}

bool UI::SetField(UIElement* e, const std::string& field, const FieldValue& value)
{
    if (!Need(e, "SetField")) return false;
    return Comps::SetFieldOf([e](Reflector& r) { e->Reflect(r); }, "UI element '" + e->name + "'", field, value);
}

std::vector<std::string> UI::Fields(UIElement* e)
{
    if (!Need(e, "Fields")) return {};
    return Comps::FieldsOf([e](Reflector& r) { e->Reflect(r); });
}

} // namespace BE
