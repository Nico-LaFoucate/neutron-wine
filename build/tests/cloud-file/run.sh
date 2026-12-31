#!/bin/bash
# run.sh <runtime folder>: what cldapi.dll says about ordinary files, 64 and 32 bit, in a prefix of its own, no screen needed.
# Good: "0x80070178" for the first line and no "ENDED" (before d89 every line is "ENDED 0x80000100"). Build:
# x86_64-w64-mingw32-gcc -O1 -o cloudfile64.exe cloudfile.c; i686-w64-mingw32-gcc -O1 -o cloudfile32.exe cloudfile.c
here=$(cd "$(dirname "$0")" && pwd); rt=$(cd "$1" && pwd) || exit 2; t=$(mktemp -d) || exit 2
export WINEPREFIX=$t/pfx HOME=$t WINEDEBUG=-all WINEDLLOVERRIDES='mscoree=;mshtml=;winemenubuilder.exe=;winedbg.exe='; unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS
timeout 90 "$rt/bin/wine" wineboot -i >/dev/null 2>&1
for w in 64 32; do echo "== $w bit"; timeout 200 "$rt/bin/wine" "$here/cloudfile$w.exe" 2>/dev/null | tr -d '\r'; done; timeout 20 "$rt/bin/wineserver" -k; rm -rf "$t"
