#!/bin/bash
# run.sh <runtime folder> [find|list]: x86_64-w64-mingw32-gcc -o unlinked.exe unlinked.c first. A prefix of its own, no screen, in a
# pid namespace that ends with this script (a server without d38 needs kill -9). The first start of a fresh prefix takes about 10 s,
# so a control run ("none") goes first. Good: "END wrong 0" twice. Bad: the TEST line is missing and the server's time goes up.
here=$(cd "$(dirname "$0")" && pwd); rt=$(cd "$1" && pwd) || exit 2; t=$(mktemp -d) || exit 2; mkdir -p "$t/pfx" "$t/run"; chmod 700 "$t/run"
export WINEPREFIX=$t/pfx HOME=$t XDG_RUNTIME_DIR=$t/run WINEDEBUG=-all WINEDLLOVERRIDES='mscoree=;mshtml=;winemenubuilder.exe='
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS
timeout -k 2 60 unshare --user --map-current-user --pid --fork --mount-proc --kill-child bash -c 'rt=$1; exe=$2; shift 2
"$rt/bin/wine" wineboot -i >/dev/null 2>&1; "$rt/bin/wine" reg add "HKCU\\Software\\Wine\\Drivers" /v Graphics /d null /f >/dev/null 2>&1; sleep 1
"$rt/bin/wine" "$exe" none 2>/dev/null; echo "control exit $?"
("$rt/bin/wine" "$exe" "$@" 2>/dev/null; echo "TEST exit $?") & p=$!
for i in 1 2 3 4 5 6; do sleep 1; kill -0 $p 2>/dev/null || break; ps -eo cputimes,comm | grep wineserver; done' x "$rt" "$here/unlinked.exe" "${@:2}"
