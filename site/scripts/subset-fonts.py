#!/usr/bin/env python3
"""Cut the site's three variable fonts down to what the site uses.

The build does not run this; its output, src/fonts/*.woff2 and
src/fonts/coverage.json, is committed. Run it again when a page needs a
character the fonts lack (scripts/check-glyphs.mjs fails the build and names
it): add the character to EXTRAS and run

    python -m venv .venv-fonts
    .venv-fonts/Scripts/python -m pip install fonttools==4.55.3 brotli==1.1.0   # bin/ on Linux
    .venv-fonts/Scripts/python scripts/subset-fonts.py

from site/. The sources are the upstream variable fonts at a pinned
google/fonts commit, checked by sha256 and cached in .font-cache/.

What each face keeps (measured over all 83 built pages at 1440 and 390 px,
2026-11-03; docs/results/raw/site-fonts.txt):
- every character in Basic Latin and Latin-1, plus EXTRAS: the non-Latin-1
  characters the site uses, and a few neighbours a new page is likely to
  need (primes, arrows, super- and subscript digits);
- the axis ranges the CSS uses, with a little room: Source Serif weight
  400-700 (used: 400, 600, 650) and optical size 10-24 (text is set at
  12.5-21 px); Archivo weight 400-900 (used: 500-860) and width 62-100%
  (used: 68-100%); JetBrains Mono weight 400-800 (used: 400-800);
- fontTools' default layout features (kerning, ligatures, marks, contextual
  alternates) plus the four numeral features the CSS can ask for, and the
  font's prep program (scan-conversion control; there are no glyph hints).

Narrowing an axis makes fontTools re-solve and round the variation deltas,
so an advance width can move by a unit or so in 1000 at a given weight and
size: invisible, but now and then a line breaks one word earlier or later.
"""
import hashlib, io, json, sys, urllib.request
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SITE = Path(__file__).resolve().parent.parent
OUT = SITE / "src" / "fonts"
CACHE = SITE / ".font-cache"
COMMIT = "2fe1e8c6b137fb13041a7cfca6fdcd8a910ea4dc"  # google/fonts, 2026-11-03
BASE = f"https://raw.githubusercontent.com/google/fonts/{COMMIT}/ofl/"

FACES = [
    # (output, upstream path, sha256, axis limits)
    ("source-serif-4.woff2", "sourceserif4/SourceSerif4%5Bopsz,wght%5D.ttf",
     "97b2d4da6e3cb494b5a1e66ae176914d852ccabef49e0c02c0df25f3e39aca0b",
     {"wght": (400, 700), "opsz": (10, 24)}),
    ("source-serif-4-italic.woff2", "sourceserif4/SourceSerif4-Italic%5Bopsz,wght%5D.ttf",
     "15fbc7e4679489a501998c3669272637a6646388ef7e4bd77eebb5bf967a1f42",
     {"wght": (400, 700), "opsz": (10, 24)}),
    ("archivo.woff2", "archivo/Archivo%5Bwdth,wght%5D.ttf",
     "0e094a7d3c7c4c25cf1310c4b30014f1dae9332220b1c2c88f4fa996f0b05053",
     {"wght": (400, 900), "wdth": (62, 100)}),
    ("jetbrains-mono.woff2", "jetbrainsmono/JetBrainsMono%5Bwght%5D.ttf",
     "48715a42ec242c21e9f02692891e147d022299a52e48d5e413e1a942193ffeda",
     {"wght": (400, 800)}),
]

# Used on the site today (outside Latin-1), then likely neighbours. A face
# keeps whichever of these it has.
EXTRAS = (
    "ΣαβθλŁłŒœ–—‘’“”•…⁴₀→−√≈≤≥"
    "─▀▁▂▃▄▅▆▇█░▒▓"
    "‐‑‒‚„′″‹›‰€™←↑↓↔≠∞∓⁰¹²³⁵⁶⁷⁸⁹₁₂₃₄₅₆₇₈₉ı"
)
# On the site but in none of the three fonts; the system fallback draws
# them, as it always has. check-glyphs.mjs accepts these.
SYSTEM = "♔♕♖♗♘♙♚♛♜♝♞♟◐☑✓︎"
NUMERALS = ["tnum", "lnum", "pnum", "onum"]


def source(path, sha):
    CACHE.mkdir(exist_ok=True)
    f = CACHE / path.split("/")[-1].replace("%5B", "[").replace("%5D", "]")
    if not f.exists():
        urllib.request.urlretrieve(BASE + path, f)
    got = hashlib.sha256(f.read_bytes()).hexdigest()
    if got != sha:
        sys.exit(f"{f.name}: sha256 {got}, expected {sha}")
    return f


def main():
    OUT.mkdir(exist_ok=True)
    unicodes = sorted(set(range(0x20, 0x7F)) | set(range(0xA0, 0x100)) | {ord(c) for c in EXTRAS})
    coverage = {"system": [ord(c) for c in SYSTEM]}
    for out, path, sha, limits in FACES:
        font = TTFont(source(path, sha))
        o = subset.Options()
        o.hinting = True  # keeps prep (scan-conversion control); the fonts carry no glyph hints
        o.notdef_outline = True
        o.layout_features = o.layout_features + NUMERALS
        s = subset.Subsetter(o)
        s.populate(unicodes=unicodes)
        s.subset(font)  # before the axis cut: the other order trips fontTools 4.55
        font = instancer.instantiateVariableFont(font, limits)
        font.flavor = "woff2"
        buf = io.BytesIO()
        font.save(buf)
        (OUT / out).write_bytes(buf.getvalue())
        coverage[out] = sorted(font.getBestCmap())
        axes = ", ".join(f"{a.axisTag} {a.minValue:g}-{a.maxValue:g}" for a in font["fvar"].axes)
        print(f"{out:30} {len(buf.getvalue()):7d} bytes  {len(coverage[out]):3d} chars  {axes}")
    (OUT / "coverage.json").write_text(json.dumps(coverage) + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
