#!/usr/bin/env python3
"""place.py <wine> <winctl.exe> <session bus address> : GNOME, two 1920x1080 monitors at 100 %, side by side (d39 readback-output, d41 restore-frame)
A nested gnome-shell with org.gnome.Shell.Eval allowed (unsafe mode) and auto-maximize off; WAYLAND_DISPLAY and a prefix of its own are set by the caller.
winctl.exe is ../whole-window-surface/winctl.c. For each window: where Win32 has it and where Mutter has it, at the start, maximized by Mutter, restored by the program.
Then "sweep": Mutter puts a window at places all over both monitors, maximizes and un-maximizes it; Win32 must be where Mutter has it, less the top bar of the
monitor with the larger part. Run it with the pointer on each monitor once (Mutter opens windows there): a first version of d39 was right with the pointer on one only.
Good: "right" in every line, 277's sweep has 7 to 8 of 10. Without d39: Win32 1920 too far right; with the first monitor's area known (a window on monitor 1 first): zoomed 0 and still maximized
after SW_RESTORE. Without d41: the frame of 2000x1100 is 1920x1080 after the restore."""
import subprocess, sys, time
wine, exe, bus = sys.argv[1:4]
def mutter(js, wait=1.3):
    r = subprocess.run(['timeout', '15', 'gdbus', 'call', '--address', bus, '--dest', 'org.gnome.Shell', '--object-path', '/org/gnome/Shell', '--method', 'org.gnome.Shell.Eval',
                        "let w=global.display.list_all_windows().find(w=>w.get_title()=='bw2'); " + js], capture_output=True, text=True).stdout
    time.sleep(wait); return r.split('"')[1] if '"' in r else r
def frame(): return [int(v) for v in mutter("let r=w.get_frame_rect(); [r.x,r.y,r.width,r.height].join(' ')", 0).split()]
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
BAR = 32   # height of GNOME's top bar on the first monitor
for w, h in ((1200, 800), (2000, 1000)):
    p = subprocess.Popen([wine, exe, 'over', str(w), str(h), '1950', '0'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    p.stdout.readline(); time.sleep(1.5); good = 0; places = [(1920 - w + 28, 60), (1892, 60), (1900 - w // 2, 60), (-300, 60), (4140 - w, 60), (-52, 60), (648, 341), (1267, 365)]
    for x, y in places:
        mutter('w.move_frame(true,%d,%d);' % (x, y), .4); mutter('w.maximize(3);', .7); mutter('w.unmaximize(3);', .8)
        p.stdin.write('info\n'); p.stdin.flush(); win = [int(v) for v in next(l for l in p.stdout if l.startswith('INFO')).split()[2:6]]; f = frame()
        one, two = [max(0, min(f[0] + f[2], a + 1920) - max(f[0], a)) for a in (0, 1920)]; ok = win[:2] == [f[0], f[1] - (BAR if one >= two else 0)]; good += ok
        if not ok: print('  WRONG at %d,%d: Win32 %s Mutter %s' % (x, y, win, f))
    print('sweep %dx%d: %d of %d right' % (w, h, good, len(places)), flush=True); p.stdin.close(); p.wait(10)
