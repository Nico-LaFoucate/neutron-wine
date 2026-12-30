#!/bin/bash
# run.sh OUTDIR WINE [VAR=value..] -- run the test in the prefix $WINEPREFIX. It needs a desktop: it opens one file dialog and presses Open by itself.
# Good: PASSED, 64 and 32 bit. Before the patches, or with NEUTRON_FD_FASTOPEN=0 / NEUTRON_SHELL_ITEM_PARENT=0, "Open takes less than a
# second" / "reading the paths takes less than a second" FAIL (about 6 to 9 s each for 4,000 files); the rest is ok before and after.
cd "${1:?outdir}" || exit 1; W=${2:?wine}; shift 2; [ -n "$WINEPREFIX" ] || { echo "set WINEPREFIX to a test prefix"; exit 1; }
rc=0; for p in open-many-files.exe open-many-files32.exe; do env "$@" timeout 90 "$W" "./$p" 2>/dev/null < /dev/null || rc=1; done; exit $rc
