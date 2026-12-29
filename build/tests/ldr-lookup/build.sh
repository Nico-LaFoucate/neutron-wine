#!/bin/bash
# build.sh OUTDIR -- build the lookup test (needs clang, lld, llvm-dlltool)
set -e; H=$(cd "$(dirname "$0")" && pwd); O=${1:?outdir}; mkdir -p "$O"; cd "$O"
T="--target=x86_64-pc-windows-msvc -O1 -fno-builtin -fno-stack-protector -mno-stack-arg-probe -Wno-everything"
def() { local d=$1; shift; printf 'LIBRARY %s.dll\nEXPORTS\n' "$d" > "$d.def"; printf '%s\n' "$@" >> "$d.def"; llvm-dlltool -m i386:x86-64 -d "$d.def" -l "$d.lib"; }
def kernel32 GetStdHandle WriteFile ExitProcess GetCommandLineA CreateThread Sleep LoadLibraryA FreeLibrary GetModuleHandleA GetProcAddress RaiseException VirtualAlloc
def ntdll RtlLookupFunctionEntry RtlVirtualUnwind RtlCaptureContext __C_specific_handler
clang $T -c "$H/lookup.c" -o lookup.o; clang $T -c "$H/frames.c" -o frames.o; clang $T -c "$H/rbp.s" -o rbp.o
lld-link /nologo /entry:start /subsystem:console /nodefaultlib /out:lookup.exe lookup.o frames.o rbp.o kernel32.lib ntdll.lib
lld-link /nologo /dll /entry:entry /nodefaultlib /out:frames.dll frames.o rbp.o kernel32.lib
for i in 1 2 3 4 5 6 7 8; do cp frames.dll x$i.dll; done
