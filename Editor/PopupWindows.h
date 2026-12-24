// =============================================================================
//  PopupWindows.h  -  The real desktop windows behind Window Popup components.
//
//  In Play mode, a Window Popup component (Plugins/Windows) asks for a window; this
//  opens it, loads + plays the popup's scene next to the main one (or shows the same
//  scene through another camera), draws it every frame, and gives its UI the mouse.
//  Scripts in both scenes can reach each other (GameData, Popups::, Comps::).
//
//  Drawing: everything is rendered in the editor's own OpenGL context into an
//  off-screen image, then copied into the popup window (its context shares textures).
//
//  Full screen (Project Settings > General > Window Popups, always on Android): no window - the
//  newest popup takes over the Game view, and everything under it (the main scene, older popups)
//  pauses until it closes. Back / Escape closes it when its Can Close is on.
// =============================================================================
#pragma once
#include "Rendering/RenderHooks.h"
#include "Graphics/Framebuffer.h"
#include <vector>
#include <memory>
#include <cstdint>

struct GLFWwindow;

namespace BE {

class EditorApp;
class Scene;
class Brick;
class Component;

class PopupWindows {
public:
    ~PopupWindows();
    void Update(EditorApp& app, float dt);     // after the main scene's Tick: windows <-> components, tick, mouse
    void Render(EditorApp& app);               // draws every popup into its window (end of the frame)
    void CloseAll();                           // Stop / quit: ends their scenes, closes the windows
    GLFWwindow* FocusedWindow() const;         // a popup window has the keyboard (game input goes there)
    size_t Count() const { return m_popups.size(); }

    // Full-screen popups: the one on top replaces the game's picture, and the game under it is paused
    struct ScreenView {
        Scene*         scene = nullptr;      // what to show (null = no full-screen popup open)
        ICameraSource* camera = nullptr;     // through which camera (null = the scene has none)
        bool           ownScene = false;     // its own scene (false = the main scene through another camera)
        bool           showUI = false;       // draw its screen UI layers and give them the mouse / touch
        bool           canClose = false;     // Back / Escape closes it
    };
    bool       Covering() const;             // a full-screen popup is showing: don't tick the main scene
    ScreenView TopScreen() const;

private:
    // the scene's popup components, found again only when its bricks / components change
    struct Source { IWindowPopup* popup; Component* component; Brick* brick; };
    std::vector<Source> m_sources;
    uint64_t m_sourcesVersion = 0;
    struct Popup {
        IWindowPopup*          source = nullptr;
        uint64_t               ownerBrick = 0;
        PopupWindowDesc        desc;
        GLFWwindow*            window = nullptr;   // null when shown full screen
        bool                   screen = false;     // full screen instead of a window
        std::unique_ptr<Scene> scene;          // its own scene (null = shows the main scene)
        Scene*                 view = nullptr; // the scene it shows
        Framebuffer            fb;             // rendered here, then copied into the window
        unsigned int           blitFbo = 0;    // lives in the window's context
    };
    void Open(EditorApp& app, IWindowPopup* source, Brick* owner);
    void Close(Popup& p, bool notify);
    void FeedMouse(Popup& p);
    bool SourceAlive(EditorApp& app, const Popup& p) const;
    int  TopScreenIndex() const;               // the newest full-screen popup, -1 = none

    std::vector<std::unique_ptr<Popup>> m_popups;
};

} // namespace BE
