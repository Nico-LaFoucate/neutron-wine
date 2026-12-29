import sys, json, numpy as np
from PIL import Image
a = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(int); R, G, B, C, M = (255,0,0), (0,192,0), (0,0,255), (0,255,255), (255,0,255)
full = a
def f(x0, y0, x1, y1, c): return float((np.abs(a[y0:y1, x0:x1] - np.array(c)).max(2) < 6).mean())
best = None
for off in (32, 0):
    a = full[off:]
    t = {'whole': f(100,100,300,200,R), 'around-child': min(f(400,100,600,125,R), f(400,125,450,175,R), f(400,175,600,200,R)), 'child-half': f(450,125,490,175,B), 'child-rest': f(490,125,550,175,C),
     'corners': min(f(700,100,720,120,R), f(880,180,900,200,R)), 'middle-kept': f(720,120,880,180,G), 'held-dc': f(1000,100,1200,200,R), 'resized': f(100,300,740,630,R), 'B-child': f(1340,120,1440,180,M), 'B-child-around': f(1300,100,1500,120,G), 'window6-gone': 1 - max(f(1600,100,1800,200,G), f(1600,100,1800,200,R))}
    if best is None or sum(t.values()) > sum(best[0].values()): best = (t, off)
t, off = best
bad = [k for k, v in t.items() if v < .995]; print('SCREEN off', off, len(t), 'checks', len(bad), 'bad', {k: round(t[k], 2) for k in bad})
