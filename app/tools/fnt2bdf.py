"""A Playdate font (.fnt and its table PNG, as Panic's Playdate SDK ships them) as a BDF for fm1-base's font generator:
each glyph's pixels as drawn, its advance the .fnt's width plus its tracking, the rows cropped to the ASCII glyphs' ink.
The font itself is not changed (Roobert, Panic Inc., CC BY 4.0: app/fonts/roobert/NOTICE.md)."""
import re
import sys
from pathlib import Path

from PIL import Image


def convert(fnt, out):
    fnt, out = Path(fnt), Path(out)
    png = next(fnt.parent.glob(fnt.stem + "-table-*.png"))
    cw, ch = map(int, re.search(r"-table-(\d+)-(\d+)", png.name).groups())
    im = Image.open(png).convert("RGBA")
    cols = im.width // cw
    tracking, order = 0, []
    for line in fnt.read_text().splitlines():
        if line.startswith("tracking="):
            tracking = int(line.split("=")[1])
            continue
        parts = line.split("\t")
        if line.startswith("--") or len(parts) < 2:
            continue
        c, w = parts[0], parts[-1]
        if c == "space":
            c = " "
        if len(c) != 1 or not w.strip().isdigit():
            continue                         # (kerning pairs)
        order.append((c, int(w)))

    def ink(x, y):
        r, g, b, a = im.getpixel((x, y))
        return a > 128 and (r + g + b) < 384

    gl = {}
    for i, (c, w) in enumerate(order):
        gx, gy = (i % cols) * cw, (i // cols) * ch
        if 32 <= ord(c) <= 126:
            gl[c] = (w, [[ink(gx + x, gy + y) for x in range(cw)] for y in range(ch)])
    rows = [y for c, (w, b) in gl.items() if c != "|" for y in range(ch) if any(b[y])]
    top, bot = min(rows), max(rows)
    hb = gl["H"][1]
    base = max(y for y in range(ch) if any(hb[y])) + 1
    H, desc = bot - top + 1, (bot + 1) - base
    o = ["STARTFONT 2.1", "FONT " + fnt.stem, "SIZE %d 75 75" % H, "FONTBOUNDINGBOX %d %d 0 %d" % (cw, H, -desc),
         "STARTPROPERTIES 2", "FONT_ASCENT %d" % (H - desc), "FONT_DESCENT %d" % desc, "ENDPROPERTIES", "CHARS %d" % len(gl)]
    nb = (cw + 7) // 8 * 8
    for c, (w, b) in gl.items():
        o += ["STARTCHAR U+%04X" % ord(c), "ENCODING %d" % ord(c), "SWIDTH 500 0", "DWIDTH %d 0" % (w + tracking),
              "BBX %d %d 0 %d" % (cw, H, -desc), "BITMAP"]
        for y in range(top, bot + 1):
            v = 0
            for x in range(cw):
                if b[y][x]:
                    v |= 1 << (nb - 1 - x)
            o.append("%0*X" % (nb // 4, v))
        o.append("ENDCHAR")
    o.append("ENDFONT")
    out.write_text("\n".join(o) + "\n")
    return H


if __name__ == "__main__":
    print(convert(sys.argv[1], sys.argv[2]))
