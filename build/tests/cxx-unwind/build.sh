#!/bin/bash
# build.sh OUTDIR -- build the C++ unwind test (needs clang, lld, llvm-dlltool, python3 with pefile)
# Real C++ frames, compiled twice. clang has no __CxxFrameHandler4, so tables4.py translates the tables of the second copy.
set -e; H=$(cd "$(dirname "$0")" && pwd); O=${1:?outdir}; mkdir -p "$O"; cd "$O"; T=--target=x86_64-pc-windows-msvc
C="clang++ $T -O1 -fexceptions -fcxx-exceptions -fno-stack-protector -fno-builtin"
for d in k32 vc vc1; do llvm-dlltool -m i386:x86-64 -d "$H/$d.def" -l $d.lib; done
$C -DV=3 -c "$H/fr.cpp" -o fr3.o; $C -DV=4 -c "$H/fr.cpp" -o fr4.o; $C -c "$H/main.cpp" -o main.o; clang $T -c "$H/x.s" -o x.o
E=""; for n in guard guard2 catch_int catch_all catch_obj catch_miss rethrow throw_new nested jump; do E="$E /export:${n}4"; done
lld-link /nologo /entry:start /subsystem:console /nodefaultlib /opt:noref,noicf /include:fh4_room /include:__CxxFrameHandler4 \
  /export:fh4_room $E /out:base.exe main.o fr3.o fr4.o x.o k32.lib vc.lib vc1.lib
for m in r0 r1 r2a r2b; do python3 -I "$H/tables4.py" base.exe t-$m.exe $m; done
