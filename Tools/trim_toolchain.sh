#!/bin/sh
# trim_toolchain.sh <copy of ThirdParty/toolchain/windows-x64> - removes what compiling a game's C++ never uses (~80 MB)
# from a download's copy of the Windows compiler: interface sources (.idl, the *_i.c / *_p.c made from them), C++20
# module sources, the driver kit, the Windows Store "umbrella" libraries, and import libraries of other C runtimes (this
# compiler uses msvcrt).
set -e
TC="${1:?the copy}/x86_64-w64-mingw32"
[ -d "$TC/include" ] && [ -d "$TC/lib" ] || { echo "trim_toolchain.sh: $1 isn't the compiler"; exit 1; }
find "$TC/include" -name '*.idl' -delete
find "$TC/include" -name '*_p.c' -delete
find "$TC/include" -name '*_i.c' -not -name 'scardssp_i.c' -delete          # (sspguid.h includes that one)
find "$1/include" -name 'std.cc' -delete; find "$1/include" -name 'std.compat.cc' -delete
rm -rf "$TC/include/ddk"
for l in onecore onecore_apiset onecoreuap onecoreuap_apiset windowsapp windowscoreheadless_apiset nanosrv mincore wsmsvc \
         msvcr80 msvcr80d msvcr90 msvcr90d msvcr100 msvcr100d msvcr110 msvcr110d msvcr120 msvcr120d msvcr120_app \
         ucrt ucrtapp ucrtbase ucrtbased vcruntime140 vcruntime140d vcruntime140_app; do
    rm -f "$TC/lib/lib$l.a"
done
