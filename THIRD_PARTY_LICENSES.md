# Third-party code and licenses

Brick Engine is built on code written by other people. This file lists **all** of it: what it is, its license,
whether it ends up **inside the games you build**, and what its license asks of you. Keep this file and the
license files it points to when you share the engine.

Not legal advice - when in doubt (especially before selling a game), check the license texts or ask a lawyer.

## The short version

- **Everything is permissive** (MIT, BSD, zlib, Apache, public domain) **except FFmpeg** (LGPL-2.1, see below).
  None of it stops you from selling games or keeping your game's code closed.
- **Games you ship must credit some of these libraries**, because their code is inside every game (the game's
  player is the engine). The **"Credit in games"** column says which. **The Build window does this for you**: every
  built game gets a `LICENSES.txt` with the engine's license and exactly the credits that game needs (Windows /
  Linux / AppImage, with or without FFmpeg). Keep it with the game; you can also show it in your credits.
- **Things that change the conditions** (read these sections before you publish):
  1. [FFmpeg](#1-ffmpeg-lgpl-21---the-one-with-real-conditions) - used as a separate program (never linked), and
     only shipped in games with videos or non-WAV sounds: credit it **and** make its source available; some
     video formats may be patented.
  2. [MinGW runtime](#2-mingw-runtime---windows-games) - every Windows game: needs a credit (ZPL-2.1).
  4. [The engine's Windows compiler](#4-the-engines-windows-compiler---only-if-you-share-the-windows-download) - not in
     games; only if you share the Windows download of the engine: its GPL source has to be available.
  3. [glslang](#3-glslang---the-gpl-text-in-its-license-file) - its license file contains GPL-3 text that
     doesn't apply to anything in the engine.
  5. [Google's Android tools](#5-googles-android-tools---android-games) - never in the engine's download: each user
     downloads them from Google after reading and accepting Google's license in the Build window.

## Everything, at a glance

| Library | License | Used for | In games? | Credit in games | License file |
|---|---|---|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) 1.93 (docking) | MIT | editor UI, game UI drawing | yes | **yes** | `ThirdParty/imgui/LICENSE.txt` |
| [ImGuizmo](https://github.com/CedricGuillemet/ImGuizmo) | MIT | move / rotate / scale gizmo | yes (part of the player) | **yes** | `ThirdParty/ImGuizmo/LICENSE` |
| [GLM](https://github.com/g-truc/glm) 1.x | MIT *or* Happy Bunny (pick MIT) | math | yes | **yes** | `ThirdParty/glm/copying.txt` |
| [nlohmann/json](https://github.com/nlohmann/json) | MIT | scene / settings files | yes | **yes** | `ThirdParty/nlohmann/LICENSE.MIT` |
| [Lua](https://www.lua.org) 5.4.7 | MIT | Lua scripts | yes (built in) | **yes** | `ThirdParty/lua/LICENSE.txt` |
| [glslang](https://github.com/KhronosGroup/glslang) 15.4.0 | BSD-3-Clause + parts BSD-2 / MIT / Apache-2.0 | shader compiler (Vulkan) | yes (`libbrick_glslang.so` / `brick_glslang.dll`; Android games compile it from the source in `ThirdParty/glslang/src`) | **yes** | `ThirdParty/glslang/LICENSE.txt` |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) 1.3.275 + video codec headers (`ThirdParty/vk_video`) | Apache-2.0 | Vulkan renderer (headers only) | compiled in | **yes** (keep the license text) | `ThirdParty/vulkan/LICENSE.txt` (also covers `vk_video`) |
| [GLFW](https://www.glfw.org) 3.4 | zlib | window + input | yes (`libglfw.so.3` on Linux, built in on Windows) | no (welcome, not required) | `ThirdParty/glfw/LICENSE.md` |
| X11, Wayland and xkbcommon headers (`ThirdParty/glfw/linux-headers`, `ThirdParty/glfw/src/wayland`) | MIT / X11 style | compiling GLFW on Linux | no - names and numbers only, the libraries are the desktop's own | no | `ThirdParty/glfw/linux-headers/LICENSES.txt` |
| [stb_image](https://github.com/nothings/stb) 2.34 | public domain *or* MIT | reading images | yes | no (public domain) | `ThirdParty/stb/LICENSE` |
| [ufbx](https://github.com/ufbx/ufbx) | public domain *or* MIT | reading .fbx | yes | no (public domain) | `ThirdParty/ufbx/LICENSE` |
| [FFmpeg](https://ffmpeg.org) 7.1.1 | **LGPL-2.1-or-later** | videos, non-WAV sounds | only games that use them | **yes + source** - see 1. | `ThirdParty/ffmpeg/LICENSE.txt` |
| [mingw-w64](https://www.mingw-w64.org) runtime (start-up code, `libwinpthread-1.dll`) | ZPL-2.1, winpthreads MIT | Windows builds | every Windows game | **yes** - see 2. | `ThirdParty/mingw-runtime/COPYING.mingw-w64.txt` |
| GCC runtime (`libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libssp-0.dll`) | GPL-3.0 **with the GCC Runtime Library Exception** | C++ runtime of Windows builds | every Windows game | no - see 2. | `ThirdParty/mingw-runtime/COPYING.gcc-runtime.txt` |
| The engine's **Windows compiler** (`ThirdParty/toolchain/windows-x64`): GCC 16.2, GNU Binutils, GNU Make, MinGW-w64, busybox-w32 sh (from WinLibs and w64devkit) | GPL-3.0 / GPL-2.0 / LGPL / ZPL / MIT - see `ThirdParty/toolchain/README.md` | the Windows editor compiles projects' C++ with it | **no** - build tool only | no - see 4. | `ThirdParty/toolchain/licenses/` |
| [AppImage type2-runtime](https://github.com/AppImage/type2-runtime) | MIT | the start of every AppImage | AppImage games | **yes** | `ThirdParty/appimage/LICENSE` |
| [OpenXR loader](https://github.com/KhronosGroup/OpenXR-SDK) 1.1.65 (Khronos) + its [JsonCpp](https://github.com/open-source-parsers/jsoncpp), and on Android [jnipp](https://github.com/mitchdowd/jnipp) + android-jni-wrappers | Apache-2.0 (or MIT), JsonCpp MIT, jnipp MIT, wrappers Apache-2.0 | finding the VR headset's runtime (VR plugin) | only games with **Include VR Libraries** (`libopenxr_loader.so.1` / `openxr_loader.dll` / `libopenxr_loader.so`; built from `ThirdParty/openxr/src` by `ThirdParty/openxr/build.sh` and `Tools/Android.mk`) | **yes** | `ThirdParty/openxr/LICENSE`, `ThirdParty/openxr/src/external/*/LICENSE` |
| LLVM libc++ (`libc++_shared.so`, from Google's Android NDK) | Apache-2.0 **with LLVM Exception** | C++ runtime of Android games | every Android game | no (the LLVM Exception) | https://llvm.org/LICENSE.txt |
| Android `native_app_glue` (from Google's Android NDK) | Apache-2.0 | starting an Android game (NativeActivity) | every Android game | **yes** (keep the license text) | https://www.apache.org/licenses/LICENSE-2.0 |
| Google's **Android NDK** and platform-tools (the compiler for Android, `adb`) | Android Software Development Kit License Agreement | building Android games | **no** - build tools, downloaded by the user | no - see 5. | shown in the Build window before downloading |

Short versions of the licenses:
- **MIT / BSD / ISC / ZPL**: do anything, keep the copyright line and license text with copies (source *and*
  programs). BSD-3 and ZPL also say: don't use the authors' names to promote your product.
- **zlib**: do anything; don't claim you wrote it; mark changed source files. No credit needed in programs.
- **Apache-2.0**: like MIT, plus a patent grant from the authors; keep the license text, mark changed files.
- **Public domain**: no conditions.

## 1. FFmpeg (LGPL-2.1) - the one with real conditions

### How Brick Engine uses FFmpeg

**As two separate programs, never as a library.** The engine starts the FFmpeg command-line programs `ffmpeg`
and `ffprobe` (`ffmpeg.exe` / `ffprobe.exe` on Windows) as their own processes, gives them a file and a few
command-line options, and reads what they print through a pipe - the same way any program can run another one.
All of this is in `Engine/Media/Media.cpp`:

| Program | When | What it does | What the engine gets back |
|---|---|---|---|
| `ffprobe` | a video or non-WAV sound is opened | reads the file's details | size, frame rate, duration, sample rate, channels (text) |
| `ffmpeg` | a sound other than WAV is loaded or streamed | decodes it | raw 16-bit stereo 48 kHz sound samples |
| `ffmpeg` | a video plays | decodes, resizes and flips the frames | raw RGBA pictures, one per frame |

What that means:
- **Nothing of FFmpeg is linked into Brick Engine** - no FFmpeg headers, no `libavcodec` / `libavformat` / other
  FFmpeg libraries in the editor, the game player, your plugins or scripts. They are separate programs that sit
  next to the engine, so the LGPL covers **only `ffmpeg` / `ffprobe` themselves** - not the engine, and not your game.
- **FFmpeg is optional.** WAV sounds and GIF animations are read by the engine itself; FFmpeg is only needed for
  other sound formats and for videos. Without it those show an error and everything else works.
- **Only local files.** FFmpeg is built without network support, and the engine only lets it open files
  (`-protocol_whitelist file`). In a built game the media file is inside the `.brickpak` archive, so the engine hands
  it over as an in-memory file (Linux) or a temporary file that's deleted at the latest on the next restart
  (Windows). Nothing is encoded or sent anywhere - FFmpeg only decodes.
- **Which FFmpeg runs:** the engine's own (`ThirdParty/ffmpeg/bin/...`, copied next to the editor and into games),
  found next to the program first; if that's missing, an `ffmpeg` installed on the computer (from PATH).
- **The engine's own FFmpeg** is the unmodified FFmpeg 7.1.1 source, built by `ThirdParty/ffmpeg/build.sh`
  **without** `--enable-gpl` and `--enable-nonfree` (that keeps it LGPL), with only the formats above switched on
  and only FFmpeg's own code inside (the C library is the system's).
- **It ships only with games that need it**: the Build window adds `ffmpeg`, `ffprobe` and `FFMPEG_LICENSE.txt`
  only when the game has videos or non-WAV sounds.

### What you must do when a game includes it

The LGPL and [FFmpeg's checklist](https://ffmpeg.org/legal.html) ask you to:
- include its license text (`FFMPEG_LICENSE.txt` - done by the Build window),
- **make its source available where people download your game**: the FFmpeg 7.1.1 source
  (`git clone --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git`) plus `ThirdParty/ffmpeg/build.sh`, which shows
  exactly how it was built - e.g. as a zip next to your game's download,
- credit it: *"This software uses code of FFmpeg licensed under the LGPLv2.1; its source can be downloaded
  here: <link>"* - on the download page and in the game's credits / readme,
- not forbid reverse engineering of FFmpeg in your EULA, and spell it "FFmpeg".

**Patents** (separate from the license): the build includes decoders for H.264, H.265/HEVC and AAC. Those formats
are covered by patents in some countries, and their owners can ask commercial products for fees. For games you
sell, prefer royalty-free formats: WebM (VP8 / VP9) video, Ogg Vorbis, Opus, FLAC, WAV or MP3 audio (MP3's
patents have expired).

## 2. MinGW runtime - Windows games

Windows builds are compiled with MinGW (GCC for Windows), and every Windows `.exe` / `.dll` contains a little of
its code:
- **mingw-w64 start-up code** (built into every `.exe` and `.dll`) and **`libwinpthread-1.dll`**: ZPL-2.1 and
  MIT. Both ask that programs come with the copyright notice and license text - so **Windows games need this
  credit** (`ThirdParty/mingw-runtime/COPYING.mingw-w64.txt`).
- **`libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libssp-0.dll`** (from the engine's Windows compiler, GCC 16.2 - or
  your MinGW when you make Windows games on Linux): GPL-3.0 with the **GCC Runtime Library Exception**. The exception exists exactly so that programs compiled with GCC can ship these runtime libraries
  under any license, commercial and closed included. No conditions on your game; keep
  `COPYING.gcc-runtime.txt` with the engine.

Linux games use the C / C++ runtime already on the player's system - nothing is shipped for them.

## 3. glslang - the GPL text in its license file

`ThirdParty/glslang/LICENSE.txt` contains several licenses, including a full **"GPL 3 with special Bison
exception"** text. It only ever covered files generated by the Bison parser generator, and glslang's own license
file says Bison was removed long ago - **no GPL code is in the engine or in games**. What applies is BSD-3-Clause
(with a few files under BSD-2, MIT and Apache-2.0). The engine's copy is built without the optimizer
(SPIRV-Tools) and without HLSL support.

## 4. The engine's Windows compiler - only if you share the Windows download

The Windows editor compiles projects' C++ with its own copy of GCC (`ThirdParty/toolchain/windows-x64`, made by
`ThirdParty/toolchain/get_windows_toolchain.sh` from WinLibs and w64devkit), so Windows users install nothing. It's a
**build tool**: it's never inside games, and what it compiles is yours under any license (GCC Runtime Library
Exception). Its programs are GPL / LGPL, so **if you share the Windows download** that contains it, their source code
has to be available to the people who get it - `ThirdParty/toolchain/README.md` lists every part, its license and
where its source is. Using it yourself, or sharing games made with it, has no such condition.

## Not bundled - comes from the player's computer

The graphics driver (Vulkan / OpenGL), the C / C++ runtime on Linux (glibc, libstdc++), X11 / Wayland, the sound
system (PipeWire, PulseAudio, ALSA / Windows waveOut), and - only if you haven't built the engine's own - a
system ffmpeg. These are not part of your game, so their licenses don't apply to it.

## The engine's own code

`Engine/`, `Editor/`, `Tools/` and `Templates/` are Brick Engine's own code, under the **MIT License**
(`LICENSE`, Copyright (c) 2026 Lumine).

**Games made with Brick Engine belong to the people who make them.** They can use any license for their game,
sell it and keep its code closed. The only condition from the engine is MIT's: include its copyright notice and
license text with the game - the `LICENSES.txt` the Build window adds does that.

## 5. Google's Android tools - Android games

Building an Android game needs Google's **Android NDK** (the compiler for Android) and, to install games on a phone
from the editor, **platform-tools** (`adb`). They're under the *Android Software Development Kit License Agreement*,
which doesn't allow passing the tools on to others - so the engine's download never contains them. The Build window
downloads them straight from Google (dl.google.com) into your user folder, and only after you've read and accepted
that license there; it shows the license again, and builds nothing, whenever the person using the editor hasn't
accepted it on that computer. The engine never accepts it for anyone.

What the license says, briefly (read the full text in the Build window): you may use the tools to make apps for
Android, and the apps you make are yours; you may not copy, redistribute or reverse-engineer the tools themselves;
you have to protect your players' privacy and data; Google's tools come without warranty; disputes are under
California law.

Two small parts of the NDK do end up in every Android game, under their own open-source licenses (which the SDK
license leaves to them): the C++ runtime `libc++_shared.so` (Apache-2.0 with LLVM Exception - no credit needed) and
`native_app_glue` (Apache-2.0, compiled into the engine's Android library - keep its license text; Android games get a
`LICENSES.txt` inside the APK, in `assets/`).
