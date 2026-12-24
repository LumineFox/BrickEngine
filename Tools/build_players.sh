#!/bin/sh
# build_players.sh - builds what the downloads carry besides the Linux editor: build/windows (the Windows editor and
# player) and build/linux (the ready-made Linux player for games made on Windows). The packaging scripts run it from
# the engine folder, with ENGINE and JOBS set.

# 1. the engine's Windows compiler (downloaded and trimmed once)
[ -x ThirdParty/toolchain/windows-x64/bin/g++.exe ] || [ -f ThirdParty/toolchain/windows-x64/bin/g++.exe ] || \
    sh ThirdParty/toolchain/get_windows_toolchain.sh

# 2. the Windows editor (Release), with the toolchain's runtime DLLs next to it
rm -f build/windows/libstdc++-6.dll build/windows/libgcc_s_seh-1.dll build/windows/libwinpthread-1.dll build/windows/libssp-0.dll
make TARGET=windows CONFIG=Release -j"$JOBS"

# 3. the ready-made Linux player (Release); make puts the engine's own GLFW next to it (not the system's: an older one
#    lacks functions the player uses, and Linux games made on Windows wouldn't start)
make TARGET=linux CONFIG=Release -j"$JOBS"
strip --strip-debug build/linux/BrickEditor
if [ -f ThirdParty/glfw/linux-x64/libglfw.so.3 ]; then cp ThirdParty/glfw/linux-x64/libglfw.so.3 build/linux/; fi
sh Tools/local_libs.sh linux build/linux                  # stops here if the player wouldn't start

# 4. each built-in template's C++ (plugins + sample scripts) compiled for Linux, in build/linux/Prebuilt/<Template>,
#    plus the list of the sources they were built from (the Build window on Windows uses them when a project's C++ is
#    exactly one template's)
rm -rf build/linux/PrebuiltWork build/linux/Prebuilt
for T in Templates/*/; do
    T=$(basename "$T")
    [ -f "Templates/$T/Template.json" ] || continue
    OUTP="build/linux/Prebuilt/$T"
    rm -rf build/linux/PrebuiltWork
    mkdir -p build/linux/PrebuiltWork "$OUTP"
    cp -R "Templates/$T/Plugins" build/linux/PrebuiltWork/
    [ -d "Templates/$T/Assets" ] && cp -R "Templates/$T/Assets" build/linux/PrebuiltWork/
    (cd build/linux/PrebuiltWork && make -f "$ENGINE/Tools/Project.mk" ENGINE_DIR="$ENGINE" TARGET=linux CONFIG=Release \
        BUILD=out OBJ=obj -j"$JOBS" all)
    for f in Plugins.so GameScripts.so; do
        [ -f "build/linux/PrebuiltWork/out/$f" ] && cp "build/linux/PrebuiltWork/out/$f" "$OUTP/" && strip --strip-debug "$OUTP/$f"
    done
    python3 Tools/prebuilt_sources.py "$ENGINE/Templates/$T" > "$OUTP/Plugins.sources"
done
rm -rf build/linux/PrebuiltWork
