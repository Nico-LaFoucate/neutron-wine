#!/bin/bash
# run.sh OUTDIR WINE [RUNS] [VAR=value..] -- run the test in the prefix $WINEPREFIX. No window, no display needed.
# Good: every run of n says WRONG 0, w says "missed lookup 0", b logs the exception (with NEUTRON_SEH_DIAG=0: two lines).
cd "${1:?outdir}" || exit 1; W=${2:?wine}; N=${3:-10}; shift 2; shift; [ -n "$WINEPREFIX" ] || { echo "set WINEPREFIX to a test prefix"; exit 1; }
r() { env "${V[@]}" WINEDEBUG=err+all,fixme-all timeout 60 "$W" ./lookup.exe "$@" 2>&1 < /dev/null | grep -aE '^mode|invalid frame|dispatch exception|nhandled exception|neutron-seh'; }
V=("$@"); r cw 4; r w 8; ok=0; for i in $(seq "$N"); do o=$(r n 5); case "$o" in *"WRONG 0"*) ok=$((ok+1));; *) echo "$o" | head -3;; esac; done
echo "n: $ok of $N runs survived"; r b 1
