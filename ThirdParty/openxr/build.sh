#!/bin/sh
# Builds the OpenXR loader (Khronos, Apache-2.0 / MIT) that the VR plugin loads at run time:
#
#   sh ThirdParty/openxr/build.sh linux     -> ThirdParty/openxr/bin/linux-x64/libopenxr_loader.so.1
#   sh ThirdParty/openxr/build.sh windows   -> ThirdParty/openxr/bin/windows-x64/openxr_loader.dll   (mingw-w64)
#
# Android games build it from these same sources in Tools/Android.mk (only when Include VR Libraries is on).
# The loader finds the headset's OpenXR runtime (Meta Quest Link, SteamVR, Monado, WiVRn, ...) and passes
# the game's calls to it. Sources: src/ (OpenXR-SDK 1.1.65, see VERSION.txt); headers: include/openxr/.
set -e
cd "$(dirname "$0")"
TARGET=${1:-linux}
JOBS=$(nproc 2>/dev/null || echo 4)

SRCS="src/loader/api_layer_interface.cpp src/loader/loader_core.cpp src/loader/loader_init_data.cpp
      src/loader/loader_instance.cpp src/loader/loader_logger.cpp src/loader/loader_logger_recorders.cpp
      src/loader/loader_properties.cpp src/loader/manifest_file.cpp src/loader/runtime_interface.cpp
      src/loader/xr_generated_loader.cpp src/common/filesystem_utils.cpp src/common/object_info.cpp
      src/external/jsoncpp/src/lib_json/json_reader.cpp src/external/jsoncpp/src/lib_json/json_value.cpp
      src/external/jsoncpp/src/lib_json/json_writer.cpp"
INC="-Iinclude -Isrc -Isrc/common -Isrc/loader -Isrc/external/jsoncpp/include"

case "$TARGET" in
linux)
    CXX=${CXX:-g++}; CC=${CC:-gcc}
    OUT=bin/linux-x64; OBJ=obj/linux-x64
    DEFS="-DXR_OS_LINUX -DHAVE_SECURE_GETENV -DXR_USE_TIMESPEC"
    PIC=-fPIC
    ;;
windows)
    CXX=${CXX:-x86_64-w64-mingw32-g++-posix}; CC=${CC:-x86_64-w64-mingw32-gcc-posix}
    command -v "$CXX" >/dev/null 2>&1 || CXX=x86_64-w64-mingw32-g++
    command -v "$CC" >/dev/null 2>&1 || CC=x86_64-w64-mingw32-gcc
    OUT=bin/windows-x64; OBJ=obj/windows-x64
    DEFS="-DXR_OS_WINDOWS -DXR_USE_PLATFORM_WIN32 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_WIN32_WINNT=0x0A00"
    PIC=
    ;;
*) echo "usage: build.sh linux|windows"; exit 1 ;;
esac

mkdir -p "$OUT" "$OBJ"
OBJS=""
for s in $SRCS; do OBJS="$OBJS $OBJ/$(echo "$s" | tr '/' '_' | sed 's/\.cpp$/.o/')"; done
for s in $SRCS; do
    echo "$CXX -std=c++17 -O2 $PIC -fvisibility=hidden $DEFS $INC -c $s -o $OBJ/$(echo "$s" | tr '/' '_' | sed 's/\.cpp$/.o/')"
done | xargs -P "$JOBS" -I{} sh -c "{}"
"$CC" -std=c99 -O2 $PIC $DEFS $INC -c src/xr_generated_dispatch_table_core.c -o "$OBJ/dispatch.o"
OBJS="$OBJS $OBJ/dispatch.o"

if [ "$TARGET" = linux ]; then
    "$CXX" -shared -o "$OUT/libopenxr_loader.so.1" $OBJS -Wl,-soname,libopenxr_loader.so.1 \
        -Wl,--version-script=src/loader/openxr-loader.map -static-libstdc++ -static-libgcc -ldl -lpthread
    strip --strip-unneeded "$OUT/libopenxr_loader.so.1"
else
    # GNU ld wants a plain .def (no comments, a named LIBRARY line)
    { echo "LIBRARY openxr_loader.dll"; grep -v '^;' src/loader/openxr-loader.def | grep -v '^LIBRARY'; } > "$OBJ/loader.def"
    "$CXX" -shared -o "$OUT/openxr_loader.dll" $OBJS "$OBJ/loader.def" \
        -static-libstdc++ -static-libgcc -Wl,-Bstatic -lpthread -Wl,-Bdynamic -ladvapi32 -lshlwapi -lpathcch
    x86_64-w64-mingw32-strip --strip-unneeded "$OUT/openxr_loader.dll" 2>/dev/null \
        || strip --strip-unneeded "$OUT/openxr_loader.dll" 2>/dev/null || true
fi
rm -rf obj
echo "Built $OUT"
