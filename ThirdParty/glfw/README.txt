GLFW 3.4 (https://github.com/glfw/glfw, tag 3.4), zlib license - see LICENSE.md. The source files are unchanged.

  include/        GLFW's own headers
  src/            GLFW's source for Windows and Linux (X11 + Wayland); `make` compiles it
  src/wayland/    made from GLFW's deps/wayland/*.xml with wayland-scanner (their licenses are inside the files)
  linux-headers/  the X11, Wayland and xkbcommon headers GLFW's Linux side is compiled with, so nothing has to be
                  installed for it. Licenses: linux-headers/LICENSES.txt
  linux-x64/      a ready-made libglfw.so.3, if there is one (build_linux.sh makes it); `make` then uses it as it is
