#!/bin/bash
# Rebuilds bin/windows-x64/brick_glslang.dll from Linux with the MinGW cross compiler
# (Debian: sudo apt install mingw-w64 cmake git). Same library as build_linux.sh, for Windows.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$HERE/.build"
VERSION=15.4.0
mkdir -p "$WORK" && cd "$WORK"
[ -d src ] || git clone --depth 1 --branch $VERSION https://github.com/KhronosGroup/glslang.git src
cat > mingw.cmake <<'T'
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc-posix)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++-posix)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
T
rm -rf win && mkdir win
cmake -S src -B win -DCMAKE_TOOLCHAIN_FILE="$WORK/mingw.cmake" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
  -DENABLE_OPT=OFF -DGLSLANG_TESTS=OFF -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_HLSL=OFF -DGLSLANG_ENABLE_INSTALL=OFF \
  "-DCMAKE_CXX_FLAGS=-DGLSLANG_IS_SHARED_LIBRARY -DGLSLANG_EXPORTING" "-DCMAKE_C_FLAGS=-DGLSLANG_IS_SHARED_LIBRARY -DGLSLANG_EXPORTING"
cmake --build win -j"$(nproc)"
B=win
OSD=$(find $B -name 'libOSDependent.a' | head -1)
mkdir -p "$HERE/bin/windows-x64"
# Static C++ runtime: the DLL only needs KERNEL32 + msvcrt, nothing extra to ship
x86_64-w64-mingw32-g++-posix -shared -o "$HERE/bin/windows-x64/brick_glslang.dll" \
  -Wl,--whole-archive $B/glslang/libglslang.a $B/glslang/libglslang-default-resource-limits.a -Wl,--no-whole-archive \
  $B/glslang/libMachineIndependent.a $B/glslang/libGenericCodeGen.a $OSD $B/SPIRV/libSPIRV.a \
  -static-libgcc -static-libstdc++ -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -s
ls -la "$HERE/bin/windows-x64/brick_glslang.dll"
