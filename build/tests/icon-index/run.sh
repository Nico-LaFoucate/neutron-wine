#!/bin/bash
# run.sh <runtime folder>: iconidx64.exe and iconidx32.exe (build line in iconidx.c) in a prefix of its own, no screen needed.
# Good: "END wrong 0, handles closed 0" twice. Before d88: wrong 21 in both, and handles closed 12 in the 64-bit one.
here=$(cd "$(dirname "$0")" && pwd); rt=$(cd "$1" && pwd) || exit 2; t=$(mktemp -d) || exit 2
export WINEPREFIX=$t/pfx HOME=$t WINEDEBUG=-all WINEDLLOVERRIDES='mscoree=;mshtml=;winemenubuilder.exe=;winedbg.exe='; unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS
"$rt/bin/wine" wineboot -i >/dev/null 2>&1; "$rt/bin/wine" reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d null /f >/dev/null 2>&1
for w in 64 32; do timeout 60 "$rt/bin/wine" "$here/iconidx$w.exe" 2>/dev/null | tr -d '\r' | grep -a "${2:-WRONG\|behind\|END}"; done; timeout 20 "$rt/bin/wineserver" -k; rm -rf "$t"
