for t in lk hw; do x86_64-w64-mingw32-gcc -O1 -o $t.exe $t.c -lgdi32 -luser32; i686-w64-mingw32-gcc -O1 -o ${t}32.exe $t.c -lgdi32 -luser32; done
# wine lk.exe gdi 330 (or none, popup, icon, thread ...): watch Private_Dirty in /proc/PID/smaps_rollup from the first minute on; wine hw.exe 40000 and hw.exe 40000 icon: every "different" must be 0
