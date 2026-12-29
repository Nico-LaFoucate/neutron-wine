#!/bin/bash
# build.sh -- foreign-popup.exe next to this file. Copy it to C:\foreign-popup\ and start it with the argument a. It reads one command at a
# time from cmd.txt there: "pop 1".."pop 5" = a popup from another process (kinds: see the source), "state" writes st.txt, "own", "noown", "quit".
# page.html: the page used for the WebView2 part (select, long select, date, suggestion list, tooltip).
cd "$(dirname "$0")" && x86_64-w64-mingw32-gcc -O1 -o foreign-popup.exe foreign-popup.c -lgdi32 -luser32 -lcomctl32
