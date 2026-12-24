#!/bin/bash
# run.sh OUTDIR WINE [RUNS] [EXE] [VAR=value..] -- every case in the prefix $WINEPREFIX; a run that takes 25 s counts as hung.
# Run it without DISPLAY and WAYLAND_DISPLAY: with a display winedbg shows its crash dialog and waits for a click.
# Good: no HANG; "reported 1 backtrace 1" for all but filter-exec, filter-exit*, filter-thread, errormode, debugged*,
# loader-ruined and stack (64-bit: no stack is left for the report; the process ends).
cd "${1:?outdir}" || exit 1; W=${2:?wine}; N=${3:-5}; X=${4:-crash.exe}; shift 2; shift; shift
[ -n "$WINEPREFIX" ] || { echo "set WINEPREFIX to a test prefix"; exit 1; }
[ -z "$DISPLAY$WAYLAND_DISPLAY" ] || { echo "unset DISPLAY and WAYLAND_DISPLAY"; exit 1; }
for c in ${CASES:-plain stack heap-self heap-ruined heap-other-crash heap-other-idle loader-self loader-other-crash loader-other-idle \
         loader-ruined peb-other-idle multi multi-heap filter-exec filter-search filter-exit filter-exit-heap filter-boom \
         filter-thread errormode debugged debugged-heap}; do
  for i in $(seq "$N"); do
    s=$(date +%s%N); env "$@" timeout -k 3 25 "$W" "$X" "$c" > "$c.$i.log" 2>&1 < /dev/null; rc=$?
    ms=$((($(date +%s%N) - s) / 1000000)); e=ended; [ $rc = 124 ] || [ $rc = 137 ] && e=HANG
    echo "$c $e exit $rc reported $(grep -ac 'starting debugger' "$c.$i.log") backtrace $(grep -ac '^Backtrace:' "$c.$i.log") $ms ms"
    # a hung run stays in the prefix: end it before the next one
    [ $e = HANG ] && { "$(dirname "$W")/wineserver" -k; sleep 1; }
  done
done
