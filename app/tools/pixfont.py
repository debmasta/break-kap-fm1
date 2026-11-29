"""CHOPPAH's pixel faces: fm1-base's font generator (base/tools/gen_font.py) run on Terminus's bitmap faces, the big
roles (M, the values; L, the readouts) enlarged twice into chunky 2 x 2 pixels: the lo-fi LCD look. Run as an app
generator (fm1.toml gen), after fm1-base's own pass: it writes the same header over it."""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "base" / "tools"))
os.environ["X0X_FONTSET"] = "terminus"     # (a set it knows, to import it; the faces are set below)
import gen_font as G                       # noqa: E402

SET = [("T", "ter-u12n.bdf", 12, 1, True, 32, 95),     # footers
       ("XS", "ter-u12n.bdf", 12, 1, True, 32, 126),   # labels, units
       ("S", "ter-u16n.bdf", 16, 1, True, 32, 126),    # body
       ("B", "ter-u16b.bdf", 16, 1, True, 32, 126),    # headers, names
       ("M", "ter-u12n.bdf", 12, 2, True, 32, 95),     # values: 2 x 2 pixels
       ("L", "ter-u16b.bdf", 16, 2, True, 32, 95)]     # readouts: 2 x 2 pixels
G.SIZES = [(n, f, px, sc, pix, a, 126 if n in G.FULL else b) for n, f, px, sc, pix, a, b in SET]
G.FONTSET = "choppah pixel"
G.main(sys.argv[1])
