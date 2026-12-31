#!/bin/bash
# build.sh OUTDIR -- build the test for 64 and 32 bit (needs mingw-w64)
set -e; H=$(cd "$(dirname "$0")" && pwd); O=${1:?outdir}; mkdir -p "$O"
L="-lruntimeobject -lole32 -loleaut32 -luuid"
x86_64-w64-mingw32-gcc -O2 -Wall -s -o "$O/toast64.exe" "$H/toast.c" $L
i686-w64-mingw32-gcc -O2 -Wall -s -o "$O/toast32.exe" "$H/toast.c" $L
