// =============================================================================
//  AndroidApp.h  -  the Android side of the engine (Platform/Android/, compiled only for Android).
//
//  A game on Android is a NativeActivity: no Java code. Android loads libBrickEngine.so and calls
//  android_main() (AndroidMain.cpp) through Google's native_app_glue (from the NDK). The engine itself
//  is the same as on the PC: its window, input and Vulkan surface come through a small stand-in for
//  GLFW (AndroidGlfw.cpp), so nothing else needed changing.
//
//  The game's archive is a file inside the APK (assets/Game.brickpak, stored uncompressed and aligned):
//  it's memory-mapped straight from the APK (Files.cpp, "apk:" paths). The game's C++ code is in the
//  APK's lib/<abi>/ folder (libPlugins.so, libGameScripts.so), where Android loads libraries from.
// =============================================================================
#pragma once
#include <string>

struct android_app;
struct AAssetManager;

namespace BE {
namespace AndroidApp {
    android_app*   App();
    AAssetManager* Assets();
    void           Attach(android_app* app);      // AndroidMain, first thing
    std::string    InternalDataPath();            // the app's private folder (saves, logs, config)
    // Window + input, for the GLFW stand-in: process pending Android events (timeoutMs < 0: wait)
    void           ProcessEvents(int timeoutMs);
}
} // namespace BE
