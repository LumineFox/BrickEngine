#!/bin/bash
# Rebuilds bin/linux-x64/libbrick_glslang.so: glslang's C API (GLSL -> SPIR-V) as one small library
# the Vulkan renderer loads at runtime. Needs: git, cmake, g++, python3.
# Only glslang_* functions are exported, so it can't clash with anything else in the editor.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$HERE/.build"
VERSION=15.4.0
mkdir -p "$WORK" && cd "$WORK"
[ -d src ] || git clone --depth 1 --branch $VERSION https://github.com/KhronosGroup/glslang.git src
rm -rf linux && mkdir linux
cmake -S src -B linux -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DENABLE_OPT=OFF -DGLSLANG_TESTS=OFF -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_HLSL=OFF -DGLSLANG_ENABLE_INSTALL=OFF \
  -DCMAKE_CXX_VISIBILITY_PRESET=hidden -DCMAKE_C_VISIBILITY_PRESET=hidden -DCMAKE_VISIBILITY_INLINES_HIDDEN=ON \
  "-DCMAKE_CXX_FLAGS=-DGLSLANG_IS_SHARED_LIBRARY -DGLSLANG_EXPORTING" "-DCMAKE_C_FLAGS=-DGLSLANG_IS_SHARED_LIBRARY -DGLSLANG_EXPORTING"
cmake --build linux -j"$(nproc)"
echo '{ global: glslang_*; local: *; };' > exports.map
B=linux
mkdir -p "$HERE/bin/linux-x64"
g++ -shared -o "$HERE/bin/linux-x64/libbrick_glslang.so" -Wl,--version-script=exports.map -Wl,-soname,libbrick_glslang.so \
  -Wl,--whole-archive $B/glslang/libglslang.a $B/glslang/libglslang-default-resource-limits.a -Wl,--no-whole-archive \
  $B/glslang/libMachineIndependent.a $B/glslang/libGenericCodeGen.a $B/glslang/OSDependent/Unix/libOSDependent.a $B/SPIRV/libSPIRV.a \
  -lpthread -s
ls -la "$HERE/bin/linux-x64/libbrick_glslang.so"
