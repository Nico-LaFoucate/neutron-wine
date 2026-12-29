for t in xg2 xg3; do x86_64-w64-mingw32-gcc -O2 -o $t.exe $t.c -lgdi32 -luser32; i686-w64-mingw32-gcc -O2 -o ${t}32.exe $t.c -lgdi32 -luser32; done
# wine xg2.exe a xg2.exe (or xg232.exe on either side), full-screen screenshot after about 9 s, then: python3 check.py screenshot.png; wine xg3.exe for the lock test
