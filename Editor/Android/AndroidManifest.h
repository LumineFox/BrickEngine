// =============================================================================
//  AndroidManifest.h  -  the AndroidManifest.xml of a game's APK, written straight in Android's binary
//  XML format (what Google's aapt2 would make), so building an APK needs none of Google's build tools.
//
//  The game is a NativeActivity (no Java code): Android starts it, loads libBrickEngine.so and calls
//  the engine's android_main().
// =============================================================================
#pragma once
#include "Android/AndroidCrypto.h"
#include <string>

namespace BE {
namespace Android {

struct ManifestInfo {
    std::string package = "com.company.game";   // Android's app id
    std::string label = "Game";                 // the name under the icon
    std::string versionName = "1.0";
    int  versionCode = 1;
    int  minSdk = 29;                            // Android 10 (Vulkan 1.1 phones)
    int  targetSdk = 35;
    bool debuggable = false;
    int  orientation = 6;                       // android:screenOrientation: 6 landscape (either way), 7 portrait, 4 any
    std::string libName = "BrickEngine";       // lib<libName>.so holds android_main
    bool vr = false;                            // a VR game (Include VR Libraries): headset categories, OpenXR runtime queries
};

Bytes MakeManifest(const ManifestInfo& info);

// A valid Android app id ("com.company.game"): letters, digits, _ and dots, each part starting with a letter
bool ValidPackageName(const std::string& name, std::string& problem);

} // namespace Android
} // namespace BE
