#!/bin/bash
# run.sh OUTDIR WINE MSDIR [VAR=value..] -- run the test in the prefix $WINEPREFIX and compare with Microsoft's DLLs
# MSDIR holds a genuine vcruntime140.dll and vcruntime140_1.dll (x64). No window, no display needed.
# DLL pairs, v3 handler + v4 handler: W = Wine, M = Microsoft. MM is the reference, MW is what Neutron's prefixes run.
O=$(cd "$1" && pwd); W=$2; M=$(cd "$3" && pwd); shift 3; [ -n "$WINEPREFIX" ] || { echo "set WINEPREFIX to a test prefix"; exit 1; }
for p in MM MW WW WM; do d=$O/$p; mkdir -p "$d"; cp "$O"/t-*.exe "$d"/; a=b; b=b
  [ ${p:0:1} = M ] && { cp "$M/vcruntime140.dll" "$d"/; a=n; }; [ ${p:1:1} = M ] && { cp "$M/vcruntime140_1.dll" "$d"/; b=n; }
  for m in r0 r1 r2a r2b; do L=$O/$p-$m.txt; : > "$L"; c=0
    while [ $c -lt 108 ]; do (cd "$d" && env WINEDEBUG=-all WINEDLLOVERRIDES="vcruntime140=$a;vcruntime140_1=$b" "$@" timeout 30 "$W" ./t-$m.exe $c) >> "$L" 2> /dev/null < /dev/null
      grep -aq '^END' "$L" && break; k=$(grep -a '^cell' "$L" | tail -1 | sed -E 's/^cell ([0-9]+).*/\1/')
      [ -n "$k" ] && [ "$k" -ge $c ] || { echo "$p $m: does not start"; break; }; echo " CRASH" >> "$L"; c=$((k+1)); done; done; done
python3 -I - "$O" <<'P'
import sys
def rd(p,m): return {l.split('|')[0]:l.rstrip('\n') for l in open(f'{sys.argv[1]}/{p}-{m}.txt',errors='replace') if l.startswith('cell')}
ref=rd('MM','r0')
for p in('MM','MW','WW','WM'):
    bad=[(m,ref[k],rd(p,m).get(k)) for m in('r0','r1','r2a','r2b') for k in ref if rd(p,m).get(k)!=ref[k]]
    print(p,'same as Microsoft:',4*len(ref)-len(bad),'of',4*len(ref))
    for m,a,b in bad[:2]: print('   ',m,'expected',a,'\n        got     ',b)
P
