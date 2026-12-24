#include "Windows/WindowPopup.h"
#include "Project/ProjectSettings.h"
#include <algorithm>

namespace BE {

static std::vector<WindowPopup*>& Registry()
{
    static std::vector<WindowPopup*> s;
    return s;
}

const std::vector<WindowPopup*>& WindowPopup::OpenPopups() { return Registry(); }

WindowPopup::~WindowPopup()
{
    auto& r = Registry();
    r.erase(std::remove(r.begin(), r.end(), this), r.end());
}

PopupWindowDesc WindowPopup::PopupDesc() const
{
    PopupWindowDesc d;
    d.scenePath = scene;
    d.cameraBrick = camera;
    d.title = title.empty() ? std::string("Window") : title;
    d.width = (int)std::max(64.0f, size.x);
    d.height = (int)std::max(64.0f, size.y);
    d.resizable = resizable;
    d.alwaysOnTop = alwaysOnTop;
    d.canClose = canClose;
    d.showUI = showUI;
    return d;
}

void WindowPopup::OnPopupState(bool open, Scene* popupScene)
{
    m_open = open;
    m_scene = open ? popupScene : nullptr;
    if (!open) m_want = false;                   // closed by its X button: don't open again by itself
    auto& r = Registry();
    r.erase(std::remove(r.begin(), r.end(), this), r.end());
    if (open) r.push_back(this);
}

void WindowPopup::Reflect(Reflector& r)
{
    r.Asset("Scene", scene, ".scene");
    if (scene.empty() || r.IsLoading() || r.IsSaving()) r.BrickRef("Camera", camera);
    r.Field("Title", title);
    r.Field("Size", size, Tooltip("Window size in pixels"));
    r.Field("Open On Start", openOnStart, Tooltip("Open it when Play starts (or call Popups::Open / Popups.Open)"));
    r.Field("Resizable", resizable);
    r.Field("Always On Top", alwaysOnTop, Tooltip("Some Linux desktops decide this themselves"));
    r.Field("Can Close", canClose, Tooltip("The window's X button closes it"));
    r.Field("Show UI", showUI, Tooltip("Draw the window scene's screen UI layers, and let the mouse use them"));
    if (r.IsLoading() || r.IsSaving()) return;
    if (scene.empty())
        r.Info("No Scene: the window shows THIS scene through the Camera above (or the main camera). Pick a .scene to give the window its own play space.");
    else if (ProjectSettings::Get().PopupsFullScreen())
        r.Info("Plays that scene full screen on top of this one (Project Settings > General > Window Popups; Android always). This scene pauses until it closes: Back / Escape (with Can Close), Popups::Close, or Popups::CloseThisWindow() in its scene. Scripts in both scenes can talk: GameData, Popups::FindIn / FindInMain.");
    else
        r.Info("Plays that scene in its own desktop window, next to this one (Play mode). On Android, or with Project Settings > General > Window Popups set to Full screen, it takes over the screen instead. Scripts in both scenes can talk: GameData, Popups::FindIn / FindInMain. Double-click the .scene in the Project panel to edit it.");
    if (GetScene() && GetScene()->IsPlaying()) r.Info(m_open ? "Window: open" : "Window: closed");
}

REGISTER_COMPONENT(WindowPopup, "Windows/Window Popup")

} // namespace BE
