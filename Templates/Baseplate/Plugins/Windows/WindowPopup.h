// =============================================================================
//  WindowPopup.h  (Plugin)  -  opens a second desktop window in Play mode
//  (or shows its scene full screen and pauses the game under it: Android, or
//   Project Settings > General > Window Popups = Full screen).
//
//  The window plays its own scene (a second play space: settings, inventory, a map,
//  a debug panel ...) next to the main one, or shows the SAME scene through another
//  camera. Scripts on both sides work together:
//      GameData::Set("volume", 0.8f)   /  GameData::Get("volume")      (any scene, C++ + Lua)
//      Popups::FindIn(popupBrick, "Preview")     a brick in the window's scene
//      Popups::FindInMain("Player")              a brick in the main scene (from the window)
//
//      Popups::Open(b);  Popups::Close(b);  Popups::IsOpen(b);      Lua: Popups.Open(brick) ...
//  Inside the window's scene:  Popups::CloseThisWindow()
// =============================================================================
#pragma once
#include "Engine.h"
#include "Rendering/RenderHooks.h"

namespace BE {

class WindowPopup : public Component, public IWindowPopup {
    BRICK_COMPONENT(WindowPopup)
public:
    std::string scene;               // .scene played in the window ("" = this same scene)
    uint64_t    camera = 0;          // same-scene window: which camera it shows (none = the main camera)
    std::string title = "Window";
    vec2  size { 640.0f, 480.0f };
    bool  openOnStart = false;
    bool  resizable = true;
    bool  alwaysOnTop = false;
    bool  canClose = true;           // the window's X button closes it
    bool  showUI = true;             // the window scene's screen UI layers (and their buttons) work in it

    void   Open()   { m_want = true; }
    void   Close()  { m_want = false; }
    void   Toggle() { m_want = !m_want; }
    bool   IsOpen() const { return m_open; }
    Scene* PopupScene() const { return m_open ? m_scene : nullptr; }   // the scene in the window
    bool   IsSameScene() const { return scene.empty(); }

    void Reflect(Reflector& r) override;
    void Start() override { if (openOnStart) m_want = true; }
    void OnDestroy() override { m_want = false; }
    ~WindowPopup() override;

    // IWindowPopup (the editor opens the real window)
    PopupWindowDesc PopupDesc() const override;
    bool WantsOpen() const override { return m_want; }
    void OnPopupState(bool open, Scene* popupScene) override;

    static const std::vector<WindowPopup*>& OpenPopups();   // every open one (for Popups::)

private:
    bool   m_want = false;
    bool   m_open = false;
    Scene* m_scene = nullptr;
};

} // namespace BE
