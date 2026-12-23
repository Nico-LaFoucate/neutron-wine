#!/bin/bash
# build.sh OUTDIR -- build the test for 64 and 32 bit (needs mingw-w64)
set -e; H=$(cd "$(dirname "$0")" && pwd); O=${1:?outdir}; mkdir -p "$O"
x86_64-w64-mingw32-gcc -O2 -Wall -static -s -o "$O/mme-instance-id-size.exe" "$H/mme-instance-id-size.c" -lwinmm
i686-w64-mingw32-gcc -O2 -Wall -static -s -o "$O/mme-instance-id-size32.exe" "$H/mme-instance-id-size.c" -lwinmm
