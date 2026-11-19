#!/usr/bin/python3 -I
"""tahoma-strikes-retag.py [--check|--restore] FILE...

Wine's own tahoma.ttf / tahomabd.ttf carry hand-made bitmap strikes in the tables 'EBLC' + 'EBDT' (Microsoft's Tahoma
has none: it is hinted instead). A program that reads the font file sees "this font has a bitmap for 10 px": Photoshop
then draws its panel labels with that bitmap (1-bit text) whenever Windows font smoothing says ClearType.
This moves the two table records to Apple's names for the same tables, 'bloc' + 'bdat': FreeType (Wine's rasterizer)
reads them exactly as before, Windows programs that look for EBLC/EBDT find none, as with Microsoft's file.
Only the 16-byte table records change (tag renamed, directory re-sorted) and head.checkSumAdjustment is recomputed;
every table's bytes, offset, length and checksum stay as they were.
  (default)   retag in place          --check    print the state, change nothing        --restore   back to EBLC/EBDT
"""
import sys, struct
FWD = {b'EBLC': b'bloc', b'EBDT': b'bdat'}
def u32sum(b):
    b += b'\0' * (-len(b) % 4)
    return sum(struct.unpack('>%dI' % (len(b) // 4), b)) & 0xffffffff
def process(path, mode):
    d = bytearray(open(path, 'rb').read())
    assert d[:4] in (b'\0\1\0\0', b'true', b'OTTO'), path + ': not a single sfnt font'
    n = struct.unpack('>H', d[4:6])[0]
    recs = [bytes(d[12 + 16 * i:28 + 16 * i]) for i in range(n)]
    tags = [r[:4] for r in recs]
    state = 'EBLC/EBDT' if b'EBLC' in tags else 'bloc/bdat' if b'bloc' in tags else 'no strikes'
    if mode == 'check':
        print('%s: %s' % (path.split('/')[-1], state)); return
    m = FWD if mode == 'retag' else {v: k for k, v in FWD.items()}
    if not any(t in m for t in tags):
        print('%s: nothing to do (%s)' % (path.split('/')[-1], state)); return
    recs = sorted(m.get(r[:4], r[:4]) + r[4:] for r in recs)
    d[12:12 + 16 * n] = b''.join(recs)
    for r in recs:
        if r[:4] == b'head':
            off = struct.unpack('>I', r[8:12])[0]
            d[off + 8:off + 12] = b'\0\0\0\0'
            d[off + 8:off + 12] = struct.pack('>I', (0xB1B0AFBA - u32sum(bytes(d))) & 0xffffffff)
    open(path, 'wb').write(d)
    print('%s: %s -> %s' % (path.split('/')[-1], state, 'bloc/bdat' if mode == 'retag' else 'EBLC/EBDT'))
args = sys.argv[1:]; mode = 'retag'
if args and args[0] in ('--check', '--restore'): mode = args.pop(0)[2:]
if not args: sys.exit(__doc__)
for p in args: process(p, mode)
