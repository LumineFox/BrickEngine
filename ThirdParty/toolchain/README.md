# The engine's Windows compiler

`windows-x64/` is the C++ compiler the **Windows editor** uses to compile projects' plugins and scripts (and the
Build window uses for Windows games), so Windows users don't install anything. `get_windows_toolchain.sh` makes it
(on Linux) from two downloads:

- **WinLibs** GCC for Windows - <https://winlibs.com>, release `16.2.0posix-14.0.0-msvcrt-r2`
  (<https://github.com/brechtsanders/winlibs_mingw/releases>): GCC 16.2.0, GNU Binutils 2.47, GNU Make 4.4.1,
  MinGW-w64 14.0.0 (msvcrt), POSIX threads, shared libstdc++.
- **busybox-w32** from **w64devkit** 2.11.0 (<https://github.com/skeeto/w64devkit/releases>): `bin/busybox.exe` plus
  w64devkit's tiny launchers `sh.exe`, `mkdir.exe`, `rm.exe`, `echo.exe`, `cp.exe`, `mv.exe`, `touch.exe`, `cat.exe`
  (each starts busybox as that command) - the shell and basic commands `make` needs for `Tools/Project.mk`.

Only what compiling C++ needs is kept (compiler, assembler, linker, make, headers, libraries). Nothing was modified.
`runtime/` holds the C++ runtime DLLs the Windows editor ships next to `BrickEditor.exe`, so the editor and the plugins
this compiler makes share one runtime.

It's used **only to build** - it never ends up inside games. What it compiles is yours to license any way you like
(GCC Runtime Library Exception); the runtime DLLs games ship are covered in `THIRD_PARTY_LICENSES.md`.

## Licenses (texts in `licenses/`)

| Part | Files | License | Source code |
|---|---|---|---|
| GCC 16.2.0 | `bin/g++.exe`, `c++.exe`, `gcc.exe`, `libexec/gcc/...` (cc1plus, collect2, lto-wrapper, liblto_plugin) | GPL-3.0-or-later | <https://gcc.gnu.org> (`gcc-16.2.0.tar.xz` from <https://ftp.gnu.org/gnu/gcc/>) |
| GCC runtime libraries | libstdc++, libgcc, libssp, libatomic, libgomp (`lib/`, `runtime/`) | GPL-3.0-or-later **with the GCC Runtime Library Exception 3.1** | as GCC |
| GNU Binutils 2.47 | `as`, `ld`, `ar`, `ranlib`, `nm`, `dlltool`, `strip`, `objcopy`, `objdump` | GPL-3.0-or-later | <https://ftp.gnu.org/gnu/binutils/> |
| GNU Make 4.4.1 | `bin/mingw32-make.exe` | GPL-3.0-or-later | <https://ftp.gnu.org/gnu/make/> |
| MinGW-w64 14.0.0 | Windows headers, C runtime / import libraries, winpthreads (`x86_64-w64-mingw32/`, `libwinpthread-1.dll`) | ZPL-2.1, MIT and public domain (see `../mingw-runtime/COPYING.mingw-w64.txt`) | <https://www.mingw-w64.org> |
| GMP, MPFR, MPC | `libgmp-10.dll`, `libmpfr-6.dll`, `libmpc-3.dll` (used by the compiler itself) | LGPL-3.0-or-later | <https://gmplib.org>, <https://www.mpfr.org>, <https://www.multiprecision.org/mpc/> |
| ISL | `libisl-23.dll` | MIT | <https://libisl.sourceforge.io> |
| libiconv, gettext (libintl) | `libiconv-2.dll`, `libintl-8.dll` | LGPL-2.1-or-later | <https://ftp.gnu.org/gnu/libiconv/>, <https://ftp.gnu.org/gnu/gettext/> |
| zstd, zlib | `libzstd.dll`, `zlib1.dll` | BSD-3-Clause, zlib | <https://github.com/facebook/zstd>, <https://zlib.net> |
| busybox-w32 | `bin/busybox.exe` | GPL-2.0-only | <https://github.com/rmyorston/busybox-w32>, built by <https://github.com/skeeto/w64devkit> |
| w64devkit launchers | `bin/sh.exe`, `mkdir.exe`, `rm.exe`, `echo.exe`, `cp.exe`, `mv.exe`, `touch.exe`, `cat.exe` | public domain | <https://github.com/skeeto/w64devkit> (`src/busybox-alias.c`) |

How WinLibs builds these: <https://github.com/brechtsanders/winlibs_mingw>.

**If you share the Windows download** (which contains this folder), the GPL / LGPL programs above come with one
condition: their source code must be available to the people who get them. The links above are where it is; to be
on the safe side, keep copies of those exact source archives (and WinLibs' / w64devkit's release pages) next to your
download, or offer them on request for three years (GPL-3.0 section 6 / GPL-2.0 section 3).
