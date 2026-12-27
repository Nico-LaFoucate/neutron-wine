#!/usr/bin/env python3
"""place.py <wine> <winctl.exe> <session bus address> : GNOME, two 1920x1080 monitors at 100 %, side by side (d39 readback-output, d41 restore-frame)
A nested gnome-shell with org.gnome.Shell.Eval allowed (unsafe mode) and auto-maximize off; WAYLAND_DISPLAY and a prefix of its own are set by the caller.
winctl.exe is ../whole-window-surface/winctl.c. For each window: where Win32 has it and where Mutter has it, at the start, maximized by Mutter, restored by the program.
Good: "right" in every line. Without d39: Win32 1920 too far right; with the first monitor's area known (a window on monitor 1 first): zoomed 0 and still maximized
after SW_RESTORE. Without d41: the frame of 2000x1100 is 1920x1080 after the restore."""
import subprocess, sys, time
wine, exe, bus = sys.argv[1:4]
def mutter(js):
    r = subprocess.run(['timeout', '15', 'gdbus', 'call', '--address', bus, '--dest', 'org.gnome.Shell', '--object-path', '/org/gnome/Shell', '--method', 'org.gnome.Shell.Eval',
                        "let w=global.display.list_all_windows().find(w=>w.get_title()=='bw2'); " + js], capture_output=True, text=True).stdout
    time.sleep(1.3); return r.split('"')[1] if '"' in r else r
def frame(): return [int(v) for v in mutter("let r=w.get_frame_rect(); [r.x,r.y,r.width,r.height].join(' ')").split()]
for w, h, x, y in ((1200, 800, 300, 100), (1200, 800, 2200, 100), (2000, 1100, 1950, 0), (2600, 900, 1950, 0)):
    p = subprocess.Popen([wine, exe, 'over', str(w), str(h), str(x), str(y)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def ask(cmd, want):
        p.stdin.write(cmd + '\n'); p.stdin.flush()
        for line in p.stdout:
            if line.startswith(want): return line.split()
    p.stdout.readline(); time.sleep(1.5); ok = True; row = []
    for step in ('start', 'max', 'restored'):
        if step == 'max': mutter('w.maximize(3);')
        if step == 'restored': ask('show 9', 'SHOW'); time.sleep(1.3)
        i = ask('info', 'INFO'); win = [int(v) for v in i[2:6]]; zoomed = i[i.index('zoomed') + 1]; f = frame(); row.append('%s Win32 %s zoomed %s Mutter %s' % (step, win, zoomed, f))
        if step == 'max': ok &= zoomed == '1' and f[2:3] == [1920]
        else: ok &= win[0] == f[0] and zoomed == '0' and abs(win[2] - f[2]) <= 16 and abs(win[3] - f[3]) <= 8
    print('%dx%d' % (w, h), 'right' if ok else 'WRONG', '|', ' | '.join(row), flush=True)
    p.stdin.close(); p.wait(10)
