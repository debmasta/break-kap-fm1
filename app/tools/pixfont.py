"""CHOPPAH's faces: fm1-base's font generator (base/tools/gen_font.py) run on bitmap faces. The small ones (T, XS, S: labels,
units, body) Terminus's pixels; the titles and the big values (B, M, L) Roobert, Panic's, from the Playdate SDK (CC BY
4.0, app/fonts/roobert/NOTICE.md; its sheets turned into BDFs here, tools/fnt2bdf.py). Run as an app generator (fm1.toml
gen), after fm1-base's own pass: it writes the same header over it. CHOPPAH_FACES=terminus: Terminus alone (the big ones
in chunky 2 x 2 pixels)."""
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "base" / "tools"))
sys.path.insert(0, str(HERE))
import fnt2bdf                             # noqa: E402

BDF = Path(sys.argv[1]).resolve().parent / "roobert_bdf"   # (Roobert's sheets as BDFs, next to the header)
BDF.mkdir(parents=True, exist_ok=True)
for f in (HERE.parent / "fonts" / "roobert").glob("*.fnt"):
    fnt2bdf.convert(f, BDF / (f.stem + ".bdf"))
os.environ["X0X_FONT_DIRS"] = str(BDF) + os.pathsep + os.environ.get("X0X_FONT_DIRS", "")
os.environ["X0X_FONTSET"] = "terminus"     # (a set it knows, to import it; the faces are set below)
import gen_font as G                       # noqa: E402

SET = [("T", "ter-u12n.bdf", 12, 1, True, 32, 95),     # footers
       ("XS", "ter-u12n.bdf", 12, 1, True, 32, 126),   # labels, units
       ("S", "ter-u16n.bdf", 16, 1, True, 32, 126),    # body
       ("B", "ter-u16b.bdf", 16, 1, True, 32, 126),    # headers, names
       ("M", "ter-u12n.bdf", 12, 2, True, 32, 95),     # values: 2 x 2 pixels
       ("L", "ter-u16b.bdf", 16, 2, True, 32, 95)]     # readouts: 2 x 2 pixels
if os.environ.get("CHOPPAH_FACES") != "terminus":   # (Roobert for the titles and the big values)
    SET = SET[:3] + [("B", "Roobert-10-Bold.bdf", 14, 1, True, 32, 126), ("M", "Roobert-11-Medium.bdf", 22, 1, True, 32, 95),
                     ("L", "Roobert-20-Medium.bdf", 30, 1, True, 32, 95)]
G.SIZES = [(n, f, px, sc, pix, a, 126 if n in G.FULL else b) for n, f, px, sc, pix, a, b in SET]
G.FONTSET = "choppah pixel"
G.main(sys.argv[1])
