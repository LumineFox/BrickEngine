#!/bin/sh
# local_libs.sh - makes sure everything the editor needs is in the editor's own folder.
#
#   sh Tools/local_libs.sh linux   build
#   sh Tools/local_libs.sh windows build/windows
#
# `make` runs it after every build. It reads which libraries the editor and the files next to it ask for, and which of
# them are in the folder. One that isn't: it's copied in, the engine's own (ThirdParty) first, then the system's / the
# compiler's. One that can't be found, or is the wrong version: it's named, and the script ends with an error (the
# download scripts stop on that; make only shows it).
#
# Not copied, on purpose - these belong to the computer, and a copy from another one can stop the editor or the
# graphics driver from working:
#   Linux:    the C / C++ runtime (libc, libm, libstdc++, libgcc_s: the graphics driver uses the same ones, so an older
#             copy here would stop it from loading), X11 / Wayland, OpenGL / Vulkan (they come with the driver), sound
#   Windows:  the DLLs of Windows itself
set -u
OS=${1:?linux or windows}
DIR=${2:?the folder with the editor}
CXX=${CXX:-g++}
ENGINE=$(cd "$(dirname "$0")/.." && pwd)
[ -d "$DIR" ] || { echo "local_libs.sh: no folder $DIR"; exit 1; }

is_system() {
    if [ "$OS" = linux ]; then
        case "$1" in
            ld-linux*|libc.so.*|libm.so.*|libdl.so.*|libpthread.so.*|librt.so.*|libstdc++.so.*|libgcc_s.so.*) return 0 ;;
            libX*.so.*|libxcb*.so.*|libxkbcommon*.so.*|libwayland-*.so.*|libGL*.so*|libEGL*.so*|libOpenGL.so*|libvulkan.so*|libasound.so.*|libpulse*.so.*) return 0 ;;
        esac
    else
        case "$(echo "$1" | tr 'A-Z' 'a-z')" in
            advapi32.dll|bcrypt.dll|comdlg32.dll|crypt32.dll|dbghelp.dll|dwmapi.dll|gdi32.dll|imm32.dll|kernel32.dll|msvcrt.dll) return 0 ;;
            ntdll.dll|ole32.dll|oleaut32.dll|opengl32.dll|pathcch.dll|psapi.dll|secur32.dll|setupapi.dll|shell32.dll|shlwapi.dll) return 0 ;;
            ucrtbase.dll|user32.dll|userenv.dll|version.dll|winhttp.dll|winmm.dll|ws2_32.dll|api-ms-win-*) return 0 ;;
        esac
    fi
    return 1
}

if [ "$OS" = linux ]; then
    PROGRAMS="BrickEditor BrickLauncher ffmpeg ffprobe"; LIBS="*.so *.so.*"
    # loaded while the editor runs, so no file names them as needed
    ALSO="libbrick_glslang.so:Vulkan's shader compiler
libopenxr_loader.so.1:VR headsets
ffmpeg:videos and compressed sounds
ffprobe:videos and compressed sounds"
    command -v readelf >/dev/null 2>&1 || { echo "local_libs.sh: readelf (binutils) isn't installed - not checked"; exit 0; }
    needed() { readelf -d "$1" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]$/\1/p'; }
    # -L: the file itself, not a link to it
    locate() {
        for d in "$ENGINE/ThirdParty/glfw/linux-x64" "$ENGINE/ThirdParty/glslang/bin/linux-x64" "$ENGINE/ThirdParty/openxr/bin/linux-x64"; do
            [ -f "$d/$1" ] && { echo "$d/$1"; return; }
        done
        for d in $(pkg-config --variable=libdir glfw3 2>/dev/null); do [ -f "$d/$1" ] && { echo "$d/$1"; return; }; done
        f=$("$CXX" -print-file-name="$1" 2>/dev/null); [ "$f" != "$1" ] && [ -f "$f" ] && { echo "$f"; return; }
        PATH="$PATH:/sbin:/usr/sbin" ldconfig -p 2>/dev/null | awk -v n="$1" '$1 == n && /x86-64/ { print $NF; exit }'
    }
else
    PROGRAMS="BrickEditor.exe BrickLauncher.exe ffmpeg.exe ffprobe.exe"; LIBS="*.dll"
    ALSO="brick_glslang.dll:Vulkan's shader compiler
openxr_loader.dll:VR headsets
ffmpeg.exe:videos and compressed sounds
ffprobe.exe:videos and compressed sounds"
    OBJDUMP=$(command -v x86_64-w64-mingw32-objdump || command -v objdump) || { echo "local_libs.sh: objdump (binutils) isn't installed - not checked"; exit 0; }
    needed() { "$OBJDUMP" -p "$1" 2>/dev/null | tr -d '\r' | sed -n 's/.*DLL Name: //p'; }
    locate() {
        for d in "$ENGINE/ThirdParty/toolchain/windows-x64/runtime" "$ENGINE/ThirdParty/glslang/bin/windows-x64" "$ENGINE/ThirdParty/openxr/bin/windows-x64"; do
            [ -f "$d/$1" ] && { echo "$d/$1"; return; }
        done
        f=$("$CXX" -print-file-name="$1" 2>/dev/null); [ "$f" != "$1" ] && [ -f "$f" ] && { echo "$f"; return; }
        f=$(dirname "$(command -v "$CXX" 2>/dev/null)")/$1; [ -f "$f" ] && echo "$f"
    }
fi

here() {      # is $1 in the folder? (Windows names: any capitals)
    [ -e "$DIR/$1" ] && return 0
    [ "$OS" = windows ] && [ -n "$(find "$DIR" -maxdepth 1 -iname "$1" 2>/dev/null)" ]
}

missing=""
# a copied library can need another one: go on until a round copies nothing
again=1
while [ "$again" = 1 ]; do
    again=0
    missing=""
    for f in $(cd "$DIR" && ls $PROGRAMS $LIBS 2>/dev/null | sort -u); do
        for lib in $(needed "$DIR/$f"); do
            is_system "$lib" && continue
            here "$lib" && continue
            from=$(locate "$lib")
            if [ -n "$from" ] && cp -L "$from" "$DIR/$lib"; then echo "Copied $lib into $DIR (from $from)"; again=1
            else case "$missing" in *" $lib "*) ;; *) missing="$missing $lib (needed by $f) " ;; esac; fi
        done
    done
done

# a library with the right name can still be the wrong version: every function the editor takes from it must be there.
# If one isn't, the engine's own copy goes in.
wrong=""
if [ "$OS" = linux ] && [ -z "$missing" ] && command -v ldd >/dev/null 2>&1; then
    absent() { LD_BIND_NOW=1 ldd -r "$DIR/BrickEditor" 2>&1 | sed -n 's/^undefined symbol: \([^ \t]*\).*/\1/p' | tr '\n' ' '; }
    wrong=$(absent)
    own="$ENGINE/ThirdParty/glfw/linux-x64/libglfw.so.3"
    if [ -n "$wrong" ] && [ -f "$own" ] && ! cmp -s "$own" "$DIR/libglfw.so.3"; then
        cp "$own" "$DIR/libglfw.so.3" && echo "Replaced libglfw.so.3 in $DIR with the engine's own (it was the wrong version)"
        wrong=$(absent)
    fi
fi

optional=$(echo "$ALSO" | while IFS=: read -r file what; do here "$file" || echo "    $file - $what"; done)

if [ -n "$missing" ]; then
    echo "ERROR: the editor won't start on its own - not in $DIR, and not found on this computer:"
    echo "   $missing"
fi
if [ -n "$wrong" ]; then
    echo "ERROR: the editor won't start - a library in $DIR is too old or too new for it, these functions aren't in it: $wrong"
fi
if [ -n "$optional" ]; then
    echo "warning: not in $DIR (the editor starts without it, but this won't work):"
    echo "$optional"
fi
[ -n "$missing$wrong" ] && exit 1
[ -n "$optional" ] && [ "${STRICT:-0}" = 1 ] && exit 1
[ -z "$optional" ] && echo "Everything the editor needs is in $DIR/"
exit 0
