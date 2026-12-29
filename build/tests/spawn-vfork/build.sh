#!/bin/bash
# build.sh -- spawn64.exe and spawn32.exe next to this file
cd "$(dirname "$0")" && x86_64-w64-mingw32-gcc -O2 -o spawn64.exe spawn.c -lpsapi && i686-w64-mingw32-gcc -O2 -Wl,--large-address-aware -o spawn32.exe spawn.c -lpsapi
