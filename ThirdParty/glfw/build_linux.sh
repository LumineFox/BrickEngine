#!/bin/sh
# build_linux.sh - rebuilds ThirdParty/glfw/linux-x64/libglfw.so.3: GLFW 3.4 with both X11 and Wayland.
#
# The editor and every Linux game ship this file next to themselves, so they work on Wayland and X11 desktops
# without GLFW installed. It only needs libc: GLFW opens the X11 / Wayland / libdecor libraries of the desktop
# it runs on when it starts.
#
# Needs (Debian / Ubuntu):  sudo apt install git cmake gcc libwayland-dev wayland-protocols libxkbcommon-dev \
#                               libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libdecor-0-dev
# Run from anywhere:        sh ThirdParty/glfw/build_linux.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
WORK="$HERE/linux-work"
rm -rf "$WORK"
git clone --depth 1 --branch 3.4 https://github.com/glfw/glfw.git "$WORK/src"
cmake -S "$WORK/src" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
      -DGLFW_BUILD_X11=ON -DGLFW_BUILD_WAYLAND=ON \
      -DGLFW_BUILD_EXAMPLES=OFF -DGLFW_BUILD_TESTS=OFF -DGLFW_BUILD_DOCS=OFF
cmake --build "$WORK/build" -j"$(nproc)"
mkdir -p "$HERE/linux-x64"
cp -L "$WORK/build/src/libglfw.so.3" "$HERE/linux-x64/libglfw.so.3"
strip --strip-unneeded "$HERE/linux-x64/libglfw.so.3"
rm -rf "$WORK"
echo "Built $HERE/linux-x64/libglfw.so.3 (X11 + Wayland)"
