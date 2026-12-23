#!/bin/bash
# run.sh OUTDIR WINE [VAR=value..] -- run the test in the prefix $WINEPREFIX. It opens no device and plays nothing.
# Good: "stores 4 bytes" for every device, both lists end, PASSED. It needs two devices of a kind to show the endless loop:
# winepulse lists its default device and every sink, so one sink is enough. With NEUTRON_WINMM_ID_SIZE=0 (or before the
# patch) the 64-bit program says "stores 8 bytes" and NEVER ENDS.
cd "${1:?outdir}" || exit 1; W=${2:?wine}; shift 2; [ -n "$WINEPREFIX" ] || { echo "set WINEPREFIX to a test prefix"; exit 1; }
rc=0; for p in mme-instance-id-size.exe mme-instance-id-size32.exe; do env "$@" timeout 60 "$W" "./$p" 2>/dev/null < /dev/null || rc=1; done; exit $rc
