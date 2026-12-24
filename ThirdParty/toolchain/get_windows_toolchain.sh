#!/bin/sh
# Makes ThirdParty/toolchain/windows-x64: the C++ compiler the Windows editor uses to compile projects' plugins
# and scripts, so Windows users install nothing (no MSYS2, no WSL).
#
# It's WinLibs' build of GCC for Windows (https://winlibs.com) - GCC 16.2.0, MinGW-w64 14 with msvcrt, POSIX
# threads, shared libstdc++ - cut down to what compiling C++ needs, plus a POSIX shell (busybox-w32 from
# w64devkit, https://github.com/skeeto/w64devkit, with its small launchers sh.exe, mkdir.exe, rm.exe, ...)
# because Tools/Project.mk runs a few shell commands.
# POSIX threads + msvcrt + shared libstdc++ is the same kind of runtime the engine's Windows build uses, and the
# Windows editor ships this toolchain's runtime DLLs, so editor and plugins share one C++ runtime.
#
#   sh ThirdParty/toolchain/get_windows_toolchain.sh        (on Linux; needs curl and 7z: sudo apt install p7zip-full)
#
# Result: about 370 MB in ThirdParty/toolchain/windows-x64 (about 75 MB zipped). Licenses: see
# ThirdParty/toolchain/README.md, ThirdParty/toolchain/licenses/ and THIRD_PARTY_LICENSES.md.
set -e
cd "$(dirname "$0")"
WINLIBS_TAG=16.2.0posix-14.0.0-msvcrt-r2
WINLIBS_FILE=winlibs-x86_64-posix-seh-gcc-16.2.0-mingw-w64msvcrt-14.0.0-r2.7z
W64DEVKIT_TAG=v2.11.0
W64DEVKIT_FILE=w64devkit-x64-2.11.0.7z.exe
GCCV=16.2.0
T=x86_64-w64-mingw32

mkdir -p downloads
[ -f "downloads/$WINLIBS_FILE" ] || curl -fL -o "downloads/$WINLIBS_FILE" \
    "https://github.com/brechtsanders/winlibs_mingw/releases/download/$WINLIBS_TAG/$WINLIBS_FILE"
[ -f "downloads/$W64DEVKIT_FILE" ] || curl -fL -o "downloads/$W64DEVKIT_FILE" \
    "https://github.com/skeeto/w64devkit/releases/download/$W64DEVKIT_TAG/$W64DEVKIT_FILE"

rm -rf unpack windows-x64
mkdir -p unpack/winlibs unpack/w64devkit
7z x -y -ounpack/winlibs "downloads/$WINLIBS_FILE" >/dev/null
# busybox-w32 and w64devkit's tiny launchers (mkdir.exe starts busybox.exe as mkdir, ...): make runs simple
# commands like "mkdir -p" directly as programs, without the shell, so each command Project.mk uses needs its .exe
BUSYBOX_CMDS="sh mkdir rm echo cp mv touch cat"
7z x -y -ounpack/w64devkit "downloads/$W64DEVKIT_FILE" w64devkit/bin/busybox.exe \
    $(for c in $BUSYBOX_CMDS; do printf ' w64devkit/bin/%s.exe' "$c"; done) >/dev/null
S=unpack/winlibs/mingw64
D=windows-x64
mkdir -p "$D/bin" "$D/libexec/gcc/$T/$GCCV" "$D/lib/gcc/$T" "$D/include" "$D/$T/bin"

# --- programs ---
for f in g++.exe c++.exe gcc.exe mingw32-make.exe; do cp "$S/bin/$f" "$D/bin/"; done
for f in cc1plus.exe collect2.exe lto-wrapper.exe liblto_plugin.dll; do cp "$S/libexec/gcc/$T/$GCCV/$f" "$D/libexec/gcc/$T/$GCCV/"; done
for f in as.exe ld.exe ld.bfd.exe ar.exe ranlib.exe nm.exe dlltool.exe strip.exe objcopy.exe objdump.exe; do cp "$S/$T/bin/$f" "$D/$T/bin/"; done
# the same tools under their usual names for the editor (dlltool, strip) and the gcc driver
for f in as.exe ld.exe ar.exe dlltool.exe strip.exe; do cp "$S/$T/bin/$f" "$D/bin/"; done
# a POSIX shell and the basic commands for make: busybox-w32 + w64devkit's launchers for it
cp unpack/w64devkit/w64devkit/bin/busybox.exe "$D/bin/"
for c in $BUSYBOX_CMDS; do cp "unpack/w64devkit/w64devkit/bin/$c.exe" "$D/bin/"; done

# --- the DLLs those programs need (read from their import tables, recursively) ---
need_dlls() {
    for exe in "$@"; do x86_64-w64-mingw32-objdump -p "$exe" 2>/dev/null | sed -n 's/.*DLL Name: //p'; done | sort -u
}
for dir in "$D/bin" "$D/$T/bin" "$D/libexec/gcc/$T/$GCCV"; do
    pass=0
    while [ $pass -lt 4 ]; do
        for dll in $(need_dlls "$dir"/*.exe "$dir"/*.dll); do
            [ -f "$dir/$dll" ] && continue
            for src in "$S/bin" "$S/$T/bin" "$S/libexec/gcc/$T/$GCCV"; do
                [ -f "$src/$dll" ] && { cp "$src/$dll" "$dir/"; break; }
            done
        done
        pass=$((pass + 1))
    done
done

# --- headers and libraries for compiling and linking C++ ---
cp -r "$S/include/c++" "$D/include/"
cp -r "$S/$T/include" "$S/$T/lib" "$D/$T/"
cp -r "$S/lib/gcc/$T/$GCCV" "$D/lib/gcc/$T/"
rm -rf "$D/lib/gcc/$T/$GCCV/plugin" "$D/lib/gcc/$T/$GCCV/finclude" "$D/lib/gcc/$T/$GCCV"/libcaf_*
for f in "$S"/lib/libstdc++* "$S"/lib/libssp* "$S"/lib/libgcc_s.a "$S"/lib/libatomic* "$S"/lib/libsupc++* "$S"/lib/libstdc++exp* "$S"/lib/libgomp*; do
    [ -e "$f" ] && cp -r "$f" "$D/lib/"
done
[ -d "$S/$T/$GCCV" ] && cp -r "$S/$T/$GCCV" "$D/$T/"

# --- the runtime DLLs the Windows editor and games ship (one shared C++ runtime for editor + plugins) ---
mkdir -p "$D/runtime"
for f in libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll libssp-0.dll; do cp "$S/bin/$f" "$D/runtime/"; done

cp "$S/version_info.txt" "$D/winlibs-version.txt"
rm -rf unpack
du -sh "$D"
echo "Done: $(pwd)/$D"
