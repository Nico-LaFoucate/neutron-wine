#!/bin/bash
# run.sh <runtime folder> [32]: a driver library changes the signal stack of a thread; does Wine still know the thread? 64 bit, or
# with 32 the 32-bit unix side (not for WINEARCH=wow64: no OpenCL for 32-bit programs there). In a prefix of its own, no screen and no graphics card needed (its own OpenCL loader folder keeps real drivers out).
# Good: "ok" in every line, and for worker a line that the program ends. Before d92: FAIL, no line at all, or a timeout.
# Build: gcc -O1 -shared -fPIC -o driver.so driver.c -lpthread
#        gcc -O1 -shared -fPIC -DUSE_LLVM -o driver-llvm.so driver.c -lpthread -l:libLLVM.so.23.1     (the real LLVM; any version)
#        x86_64-w64-mingw32-gcc -O1 -o signal-stack.exe signal-stack.c -luser32
#        32 bit: gcc -m32 and i686-w64-mingw32-gcc, into driver32.so, driver-llvm32.so, signal-stack32.exe
# The loader has to be ocl-icd: OCL=/path/to/its/libOpenCL.so.1 (default the one in /usr/lib or /usr/lib32)
# Before d97: 32 bit fails nearly everywhere, 64 bit fails with driver-llvm in traps, pipe, poll and remote.
here=$(cd "$(dirname "$0")" && pwd); rt=$(cd "$1" && pwd) || exit 2; b=; [ "$2" = 32 ] && b=32; t=$(mktemp -d) || exit 2; mkdir "$t/lib"
ln -s "$(readlink -f "${OCL:-/usr/lib$b/libOpenCL.so.1}")" "$t/lib/libOpenCL.so.1"
export WINEPREFIX=$t/pfx HOME=$t WINEDLLOVERRIDES='mscoree=;mshtml=;winemenubuilder.exe=;winedbg.exe=' LD_LIBRARY_PATH=$t/lib OCL_ICD_VENDORS=$t/icd
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS
timeout 90 "$rt/bin/wine" wineboot -i >/dev/null 2>&1
for z in "" 1; do [ -n "$z" ] && export TEST_ZERO=1 || unset TEST_ZERO; echo "### stale memory: ${z:+zero}${z:-a pointer}" | sed 's/zero1/zero/'
for d in driver driver-llvm; do [ -e "$here/$d$b.so" ] || continue; mkdir -p "$t/icd"; echo "$here/$d$b.so" > "$t/icd/t.icd"
  for m in suspend message hang fault syscall other traps stack end kill pipe poll remote worker; do [ $m$b = syscall32 ] && continue
    [ $m = worker ] && { [ $d = driver ] || continue; export TEST_WORKER=1; } || unset TEST_WORKER
    echo "== $d $m"; timeout -k 5 40 "$rt/bin/wine" "$here/signal-stack$b.exe" $m 2>&1 | tr -d '\r' | grep -E '^ok|^FAIL|a library made|not loaded' || echo "(no answer)"; done; done; done
timeout 20 "$rt/bin/wineserver" -k; rm -rf "$t"
