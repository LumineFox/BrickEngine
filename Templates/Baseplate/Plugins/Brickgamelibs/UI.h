// =============================================================================
//  UI.h (Brickgamelibs) - scripts and the UI Layer system (Engine/Scene/UILayer.h).
//
//  Elements are found by path: "<layer>/<element>/<child>..." (Copy Path in the
//  UI Layers tab or the Inspector gives you it). They work in Play mode.
//
//      void Start() override {
//          score = UI::Find("HUD/TopBar/Score");
//          UI::OnClick(UI::Find("HUD/Pause"), [this] { UI::ShowLayer("PauseMenu"); });
//          UI::OnValueChanged(UI::Find("Settings/Volume"), [](float v) { Log::Info("Volume %.2f", v); });
//      }
//      void Update(float) override { UI::SetText(score, "Score: " + std::to_string(points)); }
//
//  Every Inspector field works too:  UI::SetField(e, "Font Size", 40)
//  Buttons can also call a Lua function without code: pick an Event Brick +
//  Event Function in the Inspector.
//  Every function is safe with a null element (it warns once in Logs).
// =============================================================================
#pragma once
#include "Scene/UILayer.h"
#include "Brickgamelibs/Components.h"
#include <functional>
#include <string>
#include <vector>

namespace BE {

struct UI {
    // ---- finding ----
    static UIElement*  Find(const std::string& path);               // "HUD/TopBar/Score" (null if missing)
    static UILayer*    Layer(const std::string& name);
    static UIDocument* Document();                                    // the playing scene's UI (null outside Play mode)
    static std::string PathOf(const UIElement* e);

    // ---- layers ----
    static void ShowLayer(const std::string& name, bool visible = true);
    static void HideLayer(const std::string& name) { ShowLayer(name, false); }
    static bool IsLayerVisible(const std::string& name);

    // ---- elements ----
    static void        SetVisible(UIElement* e, bool visible);
    static bool        IsVisible(const UIElement* e);
    static void        SetText(UIElement* e, const std::string& text);
    static std::string GetText(const UIElement* e);
    static void        SetColor(UIElement* e, const vec4& color);     // background / tint
    static void        SetTextColor(UIElement* e, const vec4& color);
    static void        SetImage(UIElement* e, const std::string& imageOrStex);
    static void        SetPosition(UIElement* e, const vec2& position);
    static vec2        GetPosition(const UIElement* e);
    static void        SetSize(UIElement* e, const vec2& size);
    static vec2        GetSize(const UIElement* e);
    static void        SetInteractable(UIElement* e, bool on);

    // Slider: its value. Toggle: 1 = on, 0 = off. notify = also run its OnValueChanged callbacks.
    static float GetValue(const UIElement* e);
    static void  SetValue(UIElement* e, float value, bool notify = false);
    static bool  IsOn(const UIElement* e);
    static void  SetOn(UIElement* e, bool on, bool notify = false);

    static bool IsHovered(const UIElement* e);
    static bool IsPressed(const UIElement* e);
    static bool IsPointerOverUI();                // the mouse is on UI: a game can ignore that click

    // ---- events (cleared when Play stops) ----
    static void OnClick(UIElement* e, std::function<void()> fn);                // Button, Toggle
    static void OnValueChanged(UIElement* e, std::function<void(float)> fn);    // Slider, Toggle
    static void ClearCallbacks(UIElement* e);

    // ---- make / remove at runtime ----
    // parent: a layer name ("HUD") or an element path ("HUD/Panel")
    static UIElement* Create(const std::string& parent, UIType type, const std::string& name);
    static void       Destroy(UIElement* e);

    // ---- any Inspector field by name ----
    static FieldValue GetField(UIElement* e, const std::string& field);
    static bool       SetField(UIElement* e, const std::string& field, const FieldValue& value);
    static std::vector<std::string> Fields(UIElement* e);

    // (used by the Lua bindings) the id-based callback hooks
    static void AddClickCallback(uint64_t elementId, std::function<void()> fn);
    static void AddValueCallback(uint64_t elementId, std::function<void(float)> fn);
};

} // namespace BE
