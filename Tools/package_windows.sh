#!/bin/sh
# Makes the Windows download of Brick Engine (run on Linux, in the Gameengine folder):
#
#   sh Tools/package_windows.sh            -> build/BrickEngine-Windows.zip
#
# Inside: the engine source, the Windows editor (build/windows) with its runtime DLLs, the engine's Windows
# compiler (ThirdParty/toolchain/windows-x64 - so Windows users install nothing to compile plugins), and for
# making Linux games on Windows without any Linux tools: a ready-made Linux player (build/linux) and the
# built-in plugins already compiled for Linux (build/linux/Prebuilt).
#
# Needs: mingw-w64, g++, make, zip, python3, curl + 7z (only the first time, for the toolchain).
set -e
cd "$(dirname "$0")/.."
ENGINE=$(pwd)
JOBS=$(nproc 2>/dev/null || echo 4)

# 1. the Windows editor, the Linux player for games made on Windows, and the templates' plugins compiled for Linux
. Tools/build_players.sh

# 2. the zip
STAGE=build/package/BrickEngine
rm -rf build/package
mkdir -p "$STAGE"
tar --exclude=./build --exclude=./tmp --exclude='./ThirdParty/ffmpeg/src' --exclude='./ThirdParty/ffmpeg/obj-*' \
    --exclude='./ThirdParty/ffmpeg/bin/linux-x64' --exclude='./ThirdParty/toolchain/downloads' \
    --exclude='./ThirdParty/toolchain/unpack' --exclude='./ThirdParty/toolchain/windows-x64' --exclude='*/tmp' \
    --exclude='./ThirdParty/glm/doc' --exclude='./ThirdParty/glm/test' --exclude='./ThirdParty/openxr/obj' \
    --exclude='*.o' --exclude='*.d' --exclude=./imgui.ini -cf - . | tar -xf - -C "$STAGE"
# the compiler - its startup files are .o files too, so it's copied without the filters above - minus what
# compiling a game's C++ never uses
cp -R ThirdParty/toolchain/windows-x64 "$STAGE/ThirdParty/toolchain/"
sh Tools/trim_toolchain.sh "$STAGE/ThirdParty/toolchain/windows-x64"
mkdir -p "$STAGE/build/windows" "$STAGE/build/linux/Prebuilt"
# the editor and everything it loads, in one folder
for f in BrickEditor.exe BrickEditor.def libBrickEditor.a brick_glslang.dll libstdc++-6.dll libgcc_s_seh-1.dll \
         libwinpthread-1.dll libssp-0.dll openxr_loader.dll ffmpeg.exe ffprobe.exe BrickLauncher.exe; do
    [ -f "build/windows/$f" ] && cp "build/windows/$f" "$STAGE/build/windows/"
done
STRICT=1 sh Tools/local_libs.sh windows "$STAGE/build/windows"        # stops here if anything is missing
cp build/linux/BrickEditor "$STAGE/build/linux/"
cp build/linux/BrickLauncher "$STAGE/build/linux/"          # encrypted Linux games' launcher
[ -f build/linux/libglfw.so.3 ] && cp build/linux/libglfw.so.3 "$STAGE/build/linux/"
cp -R build/linux/Prebuilt/* "$STAGE/build/linux/Prebuilt/"
cat > "$STAGE/build/windows/START_HERE.txt" <<'TXT'
Brick Engine for Windows
========================

Run BrickEditor.exe (in this folder). Nothing else to install.

Keep it inside the BrickEngine folder: compiling your projects' C++ uses the engine's files two folders up
(Engine/, Tools/, ThirdParty/ - including its own C++ compiler in ThirdParty/toolchain/windows-x64).

Build > Build Game... (Ctrl+B) makes Windows games, and Linux games too: projects that use the built-in
components and Lua need nothing extra; only a project with its own C++ code needs WSL to compile that for Linux.

VR: start BrickEditor.exe --VR with your headset's runtime running (Meta Quest Link / Air Link, SteamVR ...).
Without a headset it runs in desktop mode.

More: README.md, docs/MANUAL.md, LICENSE and THIRD_PARTY_LICENSES.md in the BrickEngine folder.
TXT
(cd build/package && rm -f ../BrickEngine-Windows.zip && zip -qr -9 ../BrickEngine-Windows.zip BrickEngine)
rm -rf build/package
ls -l build/BrickEngine-Windows.zip
