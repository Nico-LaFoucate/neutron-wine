#!/bin/bash
# run.sh OUTDIR WINE -- run the test in the prefix $WINEPREFIX (made or updated by this runtime). No window, no network.
# Good: "0 failures" every time. Before the patch and with NEUTRON_TOAST=0 all classes answer REGDB_E_CLASSNOTREG (0x80040154).
cd "${1:?outdir}" || exit 1; W=${2:?wine}; [ -n "$WINEPREFIX" ] || { echo "set WINEPREFIX to a test prefix"; exit 1; }
rc=0; for p in toast64.exe toast32.exe; do echo "== $p"
  for m in sta mta read mixed show badns foreign weak cycle zero present handler; do
    timeout -s KILL 90 "$W" "./$p" $m 2>/dev/null < /dev/null || { rc=1; echo "FAIL $p $m"; }; done
  for m in absent present; do NEUTRON_TOAST=0 timeout 90 "$W" "./$p" $m 2>/dev/null < /dev/null || { rc=1; echo "FAIL $p $m, switched off"; }; done; done; exit $rc
