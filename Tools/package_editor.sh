#!/bin/sh
# package_editor.sh - makes the editor-only downloads: the finished editor, without the engine's source code.
#
#   sh Tools/package_editor.sh        -> build/BrickEditor-Linux-<version>.zip, build/BrickEditor-Windows-<version>.zip
#
# In each: the editor and the libraries it loads, the player for the other OS (so either makes Linux and Windows games),
# the licenses, and - because a project's own C++ code is compiled against them - the engine's public headers (.h),
# the headers they use from ThirdParty/ and Tools/Project.mk. No .cpp / .c of the engine or its libraries.
#
# (package_linux.sh / package_windows.sh make the other kind: the whole engine folder, source included.)
# Needs what package_windows.sh needs.
set -e
cd "$(dirname "$0")/.."
ENGINE=$(pwd)
JOBS=$(nproc 2>/dev/null || echo 4)
VERSION=$(sed -n 's/^#define BRICK_ENGINE_VERSION "\(.*\)"/\1/p' Engine/Core/Version.h)

if [ "${SKIP_BUILD:-0}" != 1 ]; then          # SKIP_BUILD=1: package what's already built
    make CONFIG=Release -j"$JOBS"
    . Tools/build_players.sh
fi

# The engine's inside: not for game code, so their headers stay out too
PRIVATE="Core/CrashReport.h Core/Crypto.h Core/Png.h Graphics/FbxLoader.h Graphics/FrameBlock.h Graphics/OpenGLDevice.h
         Graphics/VulkanDevice.h Graphics/VulkanGL.h Graphics/VulkanGLDevice.h Graphics/VulkanGLShader.h Graphics/VulkanLoader.h
         Platform/Hardware.h Platform/Sandbox.h Platform/WindowIcon.h Project/GameModule.h"

# what a project's C++ is compiled with, and the licenses   $1 = the download's folder
common() {
    (cd Engine && find . -name '*.h' -not -path './Platform/*/*' | sed 's|^\./||') | while read -r h; do
        case " $(echo $PRIVATE) " in *" $h "*) continue ;; esac
        mkdir -p "$1/Engine/$(dirname "$h")"
        cp -p "Engine/$h" "$1/Engine/$h"
    done
    mkdir -p "$1/Tools" "$1/ThirdParty/glm" "$1/ThirdParty/openxr/src/external/jsoncpp" "$1/ThirdParty/openxr/src/external/jnipp"
    cp -p Tools/Project.mk "$1/Tools/"
    cp -Rp ThirdParty/glm/glm "$1/ThirdParty/glm/"
    find "$1/ThirdParty/glm" -type f -not -name '*.hpp' -not -name '*.inl' -not -name '*.h' -delete
    cp -Rp ThirdParty/openxr/include "$1/ThirdParty/openxr/"
    for f in glm/copying.txt nlohmann/json.hpp nlohmann/LICENSE.MIT vulkan/LICENSE.txt openxr/LICENSE openxr/COPYING.adoc \
             openxr/src/external/jsoncpp/LICENSE openxr/src/external/jnipp/LICENSE imgui/LICENSE.txt ImGuizmo/LICENSE \
             lua/LICENSE.txt ufbx/LICENSE stb/LICENSE glslang/LICENSE.txt glfw/LICENSE.md appimage/LICENSE \
             mingw-runtime/COPYING.gcc-runtime.txt mingw-runtime/COPYING.mingw-w64.txt ffmpeg/LICENSE.txt ffmpeg/build.sh; do
        [ -f "ThirdParty/$f" ] || { echo "missing: ThirdParty/$f"; exit 1; }
        mkdir -p "$1/ThirdParty/$(dirname "$f")"
        cp -p "ThirdParty/$f" "$1/ThirdParty/$f"
    done
    cp -p ThirdParty/vulkan/*.h "$1/ThirdParty/vulkan/"
    cp -Rp ThirdParty/vk_video "$1/ThirdParty/"
    cp -p LICENSE THIRD_PARTY_LICENSES.md "$1/"
}

LINUX_FILES="BrickEditor BrickLauncher libglfw.so.3 libbrick_glslang.so libopenxr_loader.so.1 ffmpeg ffprobe"
WINDOWS_FILES="BrickEditor.exe BrickEditor.def libBrickEditor.a BrickLauncher.exe brick_glslang.dll openxr_loader.dll
               libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll libssp-0.dll ffmpeg.exe ffprobe.exe"
# a finished program or library, without the names of the engine's internals   $1 = from, $2 = to
linux_files()   { mkdir -p "$2"; for f in $LINUX_FILES;   do cp -p "$1/$f" "$2/"; done; strip --strip-all "$2/BrickEditor"; }
windows_files() { mkdir -p "$2"; for f in $WINDOWS_FILES; do cp -p "$1/$f" "$2/"; done; x86_64-w64-mingw32-strip --strip-all "$2/BrickEditor.exe"; }

# nothing of the source may slip in   $1 = the download's folder
check() {
    left=$(find "$1" -type f \( -name '*.cpp' -o -name '*.c' -o -name '*.cc' -o -name '*.cxx' -o -name '*.rs' -o -name '*.py' \
           -o -name 'Makefile' -o -name '*.o' -o -name '*.d' \) -not -path '*/ThirdParty/toolchain/*')
    [ -z "$left" ] || { echo "ERROR: source files in the editor-only download:"; echo "$left"; exit 1; }
}

STAGE=build/package-editor
rm -rf "$STAGE"

# ---- Linux ----
NAME="BrickEditor-Linux-$VERSION"; D="$STAGE/$NAME"
linux_files build "$D"
windows_files build/windows "$D/build/windows"
common "$D"
cp -p ThirdParty/appimage/runtime-x86_64 "$D/ThirdParty/appimage/"
cat > "$D/START_HERE.txt" <<TXT
Brick Engine $VERSION for Linux - the editor
==========================================

Run BrickEditor. Keep the folder together: move all of it, not single files out of it.

  BrickEditor, *.so*, ffmpeg ...   the editor and everything it needs
  build/windows/                   what Windows games are made from
  Engine/, ThirdParty/, Tools/     headers your own C++ code is compiled with (no engine source is in this download)
  Templates/                       the project templates, unpacked when the editor starts the first time

Lua scripts need nothing else. To compile a project's C++ you need g++ and make:
    Debian / Ubuntu:  sudo apt install g++ make          (Windows games too: sudo apt install mingw-w64)
    Fedora:           sudo dnf install gcc-c++ make
    Arch:             sudo pacman -S gcc make

Android games are built with the full engine folder, not with this download.
Help: the Documentation button in the editor (F1). Licenses: LICENSE and THIRD_PARTY_LICENSES.md.
TXT
check "$D"
STRICT=1 sh Tools/local_libs.sh linux "$D"
STRICT=1 sh Tools/local_libs.sh windows "$D/build/windows"
rm -f "build/$NAME.zip"; (cd "$STAGE" && zip -qr -9 -y "../$NAME.zip" "$NAME")
rm -rf "$D"

# ---- Windows ----
NAME="BrickEditor-Windows-$VERSION"; D="$STAGE/$NAME"
windows_files build/windows "$D"
linux_files build/linux "$D/build/linux"
cp -R build/linux/Prebuilt "$D/build/linux/"
common "$D"
# the C++ compiler for projects, without the parts compiling a game never uses
mkdir -p "$D/ThirdParty/toolchain"
cp -R ThirdParty/toolchain/windows-x64 ThirdParty/toolchain/licenses ThirdParty/toolchain/README.md "$D/ThirdParty/toolchain/"
sh Tools/trim_toolchain.sh "$D/ThirdParty/toolchain/windows-x64"
sed 's/$/\r/' > "$D/START_HERE.txt" <<TXT
Brick Engine $VERSION for Windows - the editor
============================================

Run BrickEditor.exe. Nothing else to install. Keep the folder together: move all of it, not single files out of it.

  BrickEditor.exe, *.dll, ffmpeg.exe ...   the editor and everything it needs
  build\\linux\\                             what Linux games are made from
  Engine\\, ThirdParty\\, Tools\\            headers and the compiler for your own C++ code (no engine source is in this download)
  Templates\\                               the project templates, unpacked when the editor starts the first time

Build > Build Game... (Ctrl+B) makes Windows games, and Linux games too: projects that use the built-in components and
Lua need nothing extra; only a project with its own C++ code needs WSL to compile that for Linux.
Android games are built with the full engine folder, not with this download.

VR: start BrickEditor.exe --VR with your headset's runtime running (Meta Quest Link / Air Link, SteamVR ...).
Help: the Documentation button in the editor (F1). Licenses: LICENSE and THIRD_PARTY_LICENSES.md.
TXT
check "$D"
STRICT=1 sh Tools/local_libs.sh windows "$D"
STRICT=1 sh Tools/local_libs.sh linux "$D/build/linux"
rm -f "build/$NAME.zip"; (cd "$STAGE" && zip -qr -9 "../$NAME.zip" "$NAME")
rm -rf "$STAGE"
ls -l build/BrickEditor-*-"$VERSION".zip
