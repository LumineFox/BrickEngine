// =============================================================================
//  Windows.h (Brickgamelibs) - Window Popups and sharing data between scenes.
//
//  A Window Popup (Plugins/Windows) plays a second scene in its own desktop window.
//  Scripts in the main scene and in the window's scene work together through:
//
//    GameData   values every scene can read and write (C++ and Lua alike):
//                 GameData::Set("volume", 0.8f);
//                 float v = GameData::Value("volume", 1.0f);        // with a fallback
//                 GameData::SaveToFile("Saves/settings.json");      // keep settings between runs
//    Popups     open / close windows and reach bricks on the other side:
//                 Popups::Open(b);   Popups::Toggle(b);   Popups::IsOpen(b);
//                 Brick* preview = Popups::FindIn(b, "Preview");     // in the window's scene
//                 Brick* player  = Popups::FindInMain("Player");     // from inside the window
//                 Popups::CloseThisWindow();                         // a Close button inside the window
// =============================================================================
#pragma once
#include "Brickgamelibs/Components.h"
#include <string>
#include <vector>

namespace BE {

class WindowPopup;
class Scene;

struct Popups {
    static WindowPopup* Get(const Brick* b);                 // the Window Popup component on b
    static void   Open(Brick* b);
    static void   Close(Brick* b);
    static void   Toggle(Brick* b);
    static bool   IsOpen(const Brick* b);
    static Scene* SceneOf(const Brick* popupBrick);          // the scene in its window (null when closed)
    static Brick* FindIn(const Brick* popupBrick, const std::string& name);   // a brick in that scene
    static Scene* MainScene();                               // the main game scene (Play mode)
    static Brick* FindInMain(const std::string& name);
    static bool   InPopup();                                 // the script running now is in a window's scene
    static void   CloseThisWindow();                         // from a script in a window's scene: close it
};

struct GameData {
    static void       Set(const std::string& key, const FieldValue& value);
    static FieldValue Get(const std::string& key);           // FieldValue::None if not set
    template<class T> static T Value(const std::string& key, const T& fallback) {
        FieldValue v = Get(key);
        return v.IsNone() ? fallback : v.template As<T>();
    }
    static bool Has(const std::string& key);
    static void Remove(const std::string& key);
    static void Clear();
    static std::vector<std::string> Keys();
    // A JSON file in the project (true / false, numbers, text, vectors - not bricks)
    static bool SaveToFile(const std::string& path);
    static bool LoadFromFile(const std::string& path);       // adds to / replaces what's there
};

} // namespace BE
