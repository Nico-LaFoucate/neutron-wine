#!/bin/bash
# build.sh OUTDIR -- build the test (needs x86_64-w64-mingw32-gcc; also builds crash32.exe when i686-w64-mingw32-gcc is there)
set -e; H=$(cd "$(dirname "$0")" && pwd); O=${1:?outdir}; mkdir -p "$O"
x86_64-w64-mingw32-gcc -O1 -Wall -Wno-infinite-recursion -o "$O/crash.exe" "$H/crash.c" -lntdll
if command -v i686-w64-mingw32-gcc >/dev/null; then i686-w64-mingw32-gcc -O1 -Wall -Wno-infinite-recursion -o "$O/crash32.exe" "$H/crash.c" -lntdll; fi
