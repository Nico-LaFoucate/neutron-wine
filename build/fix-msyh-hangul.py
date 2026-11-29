#!/usr/bin/env python3
"""fix-msyh-hangul.py IN.ttf OUT.ttf -- give the Hangul syllables of Wine's msyh.ttf ("Microsoft Yahei", WenQuanYi Micro Hei)
their real advance width.

What was seen (2026-11-29, InDesign 2027 installed in Korean, runtime 11.10-234, menu bar drawn by Microsoft's GDI+ through the
font link to this font): every Korean label drew its syllables on top of each other ("파일(F)" one blob wide). In the file
11170 of the 11172 syllables U+AC00..U+D7A3 carry advance 256 of 2048 units while their outlines are ~1840 units wide
(xMin 128, xMax 1968); the other two, like every kana and Han glyph, carry 2048. Only glyphs of that range whose advance is
smaller than their own outline are changed, to the font's em (the width its other full-width glyphs have). Nothing else in the
file is touched (same glyph order, outlines, names, cmap).

In the runtime: build/overlay/fonts/msyh.ttf is this script's output, committed (the build does not run it: it needs python
fontTools, and patch(1) cannot carry a binary diff; same way as Tahoma's build/tahoma-strikes-retag.py). The overlay step of
build.sh copies it over src/wine-git/fonts/msyh.ttf after _prepare, and Wine installs it as share/wine/fonts/msyh.ttf.
  IN  = the wine-tkg tree's fonts/msyh.ttf (WINE_TKG_COMMIT as pinned, = 11.10-234's share/wine/fonts/msyh.ttf)
        sha256 999207b9bcd84f38438b8c9b103cc284c31186d827d8beb9d9c6128b1a0ee75f
  OUT = build/overlay/fonts/msyh.ttf
        sha256 5c326d9b0b888f523f6d0c7167a777352425ef509f6eacf1f824c5247f58d243 (prints "hangul syllables given advance 2048: 11170")
No kill switch: it is a data file. The old file is IN above (the runtime's own msyh.ttf before 11.10-235)."""
import struct
import sys
from fontTools.ttLib import TTFont

src, dst = sys.argv[1], sys.argv[2]
f = TTFont(src)
cmap, hmtx, glyf, em = f.getBestCmap(), f["hmtx"], f["glyf"], f["head"].unitsPerEm
assert f["hhea"].numberOfHMetrics == len(f.getGlyphOrder())      # one (advance, lsb) record per glyph
gids = [f.getGlyphID(cmap[ch]) for ch in range(0xAC00, 0xD7A4)
        if ch in cmap and hmtx[cmap[ch]][0] < getattr(glyf[cmap[ch]], "xMax", 0)]

# The file is patched in place: only the advance words of those hmtx records, the hmtx checksum and head.checkSumAdjustment.
d = bytearray(open(src, "rb").read())


def checksum(b):
    b = bytes(b) + b"\0" * (-len(b) % 4)
    return sum(struct.unpack(">%dI" % (len(b) // 4), b)) & 0xFFFFFFFF


tables = {}
for i in range(struct.unpack(">H", d[4:6])[0]):
    e = 12 + 16 * i
    tables[bytes(d[e:e + 4])] = (e, *struct.unpack(">III", d[e + 4:e + 16]))        # entry, checksum, offset, length
e, _, off, length = tables[b"hmtx"]
for gid in gids:
    struct.pack_into(">H", d, off + 4 * gid, em)
struct.pack_into(">I", d, e + 4, checksum(d[off:off + length]))
he, _, hoff, _ = tables[b"head"]
struct.pack_into(">I", d, hoff + 8, 0)
struct.pack_into(">I", d, hoff + 8, (0xB1B0AFBA - checksum(d)) & 0xFFFFFFFF)
open(dst, "wb").write(d)
print("hangul syllables given advance %d: %d" % (em, len(gids)))
