#!/bin/bash
# run.sh <runtime folder>: who gets the focus when a popup inside another window holds it (active-top, d86). Needs a Wayland desk of its
# own (WAYLAND_DISPLAY) and a pointer nobody moves: both programs click. x86_64-w64-mingw32-gcc -O1 -s -static -o NAME.exe NAME.c -luser32 -lgdi32
# hostfocus, good: a, b, c focus=M; d active=H; e1, e2 active=H focus=B; f focus=B. Without the patch a, b, c focus=B; d and e2 active=M.
# kinds own (drop-down lists, owned tool windows, MDI, popup hosts; the windows answer WM_ACTIVATE themselves), good: "click on Cv" gives
# focus=M in 9*, 11*, 12*. Without the patch the edit field keeps the focus there (text EDabc). 1 to 8 are the same with and without.
here=$(cd "$(dirname "$0")" && pwd); rt=$(cd "$1" && pwd) || exit 2; [ -n "$WAYLAND_DISPLAY" ] || { echo "no desk"; exit 2; }; t=$(mktemp -d) || exit 2
export WINEPREFIX=$t/pfx HOME=$t WINEDEBUG=-all WINEDLLOVERRIDES='mscoree=;mshtml=;winemenubuilder.exe='; unset DISPLAY
"$rt/bin/wine" wineboot -i >/dev/null 2>&1; "$rt/bin/wine" reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d wayland /f >/dev/null 2>&1
timeout 60 "$rt/bin/wine" "$here/hostfocus.exe" 2>/dev/null | tr -d '\r' | grep -a "${2:-RESULT}"
timeout 60 "$rt/bin/wine" "$here/kinds.exe" own 2>/dev/null | tr -d '\r' | grep -a '^[0-9]\|on Cv\|text\|done'; timeout 20 "$rt/bin/wineserver" -k; rm -rf "$t"
