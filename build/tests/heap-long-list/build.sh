#!/bin/bash
# build.sh -- longlist64.exe and longlist32.exe next to this file
cd "$(dirname "$0")" && x86_64-w64-mingw32-gcc -O2 -o longlist64.exe longlist.c && i686-w64-mingw32-gcc -O2 -Wl,--large-address-aware -o longlist32.exe longlist.c
