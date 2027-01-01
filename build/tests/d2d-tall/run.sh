#!/bin/bash
# run.sh <runtime folder>: (DXVK, as Neutron runs) window targets larger than one Direct3D texture, in a prefix of its own. Needs a screen and Vulkan
# (software: VK_DRIVER_FILES=.../lvp_icd.json). Good: PASS for every size but the last (a HARDWARE target fails with an error). Build:
# x86_64-w64-mingw32-g++ -O1 -static -o d2tall.exe d2tall.cpp -ld2d1 -ldwrite -luuid -lgdi32 -luser32 -lole32
here=$(cd "$(dirname "$0")" && pwd); rt=$(cd "$1" && pwd) || exit 2; t=$(mktemp -d) || exit 2
export WINEPREFIX=$t/pfx HOME=$t WINEDEBUG=-all WINEDLLOVERRIDES='mscoree=;mshtml=;winemenubuilder.exe=;winedbg.exe=;d3d11,d3d10core,dxgi=n' NEUTRON_D2D_DCDIRECT=1
timeout 90 "$rt/bin/wine" wineboot -i >/dev/null 2>&1; for d in d3d11 d3d10core dxgi; do cp "$rt/lib/wine/dxvk/x86_64-windows/$d.dll" "$t/pfx/drive_c/windows/system32/" 2>/dev/null; done
for a in "300 600" "300 16000 resize" "300 23094 resize" "300 23094" "300 23094 soft resize" "23094 700" "300 23094 hw"; do
  timeout 100 "$rt/bin/wine" "$here/d2tall.exe" $a 2>/dev/null | tr -d '\r' | grep -a '^ *view\|^[0-9]*x[0-9]* type\|PASS\|FAIL'; done; timeout 20 "$rt/bin/wineserver" -k; rm -rf "$t"
