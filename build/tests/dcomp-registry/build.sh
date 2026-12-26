#!/bin/bash
# build.sh -- regx64.exe and regx32.exe next to this file; run them with "many" or "reuse" (about 25 s for each reused handle)
cd "$(dirname "$0")" && x86_64-w64-mingw32-gcc -O1 -o regx64.exe regx.c -lgdi32 -luser32 && i686-w64-mingw32-gcc -O1 -o regx32.exe regx.c -lgdi32 -luser32
