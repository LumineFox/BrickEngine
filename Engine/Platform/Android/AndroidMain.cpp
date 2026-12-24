// AndroidMain.cpp - where an Android game starts. native_app_glue (from the NDK) runs android_main() on its
// own thread once Android has started the NativeActivity; from here the engine starts exactly as a built
// game does on the PC (Editor/main.cpp, which the Android build compiles as BrickEngineMain).
#if defined(__ANDROID__)
#include "Platform/Android/AndroidApp.h"
#include <android_native_app_glue.h>
#include <android/log.h>
#include <unistd.h>
#include <string>
#include <vector>

int BrickEngineMain(int argc, char** argv);      // Editor/main.cpp's main(), renamed for Android by the Makefile

extern "C" void android_main(android_app* app)   // (C name: native_app_glue calls it)
{
    BE::AndroidApp::Attach(app);
    std::string home = BE::AndroidApp::InternalDataPath();
    if (chdir(home.c_str()) != 0) __android_log_print(ANDROID_LOG_WARN, "BrickEngine", "can't use %s as the working folder", home.c_str());

    // The game: its archive is assets/game.brickpak inside the APK, and Android games draw with Vulkan
    std::vector<std::string> args = { "BrickEngine", "--play", "apk:game.brickpak", "--renderer=vulkan" };
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(&a[0]);
    argv.push_back(nullptr);
    int code = BrickEngineMain((int)args.size(), argv.data());
    __android_log_print(ANDROID_LOG_INFO, "BrickEngine", "The game ended (%d)", code);

    // Leave the app. The engine keeps a lot of state in globals, so the next start gets a fresh process.
    ANativeActivity_finish(app->activity);
    for (int i = 0; i < 200 && !app->destroyRequested; ++i) BE::AndroidApp::ProcessEvents(10);
    _exit(code);
}
#endif
