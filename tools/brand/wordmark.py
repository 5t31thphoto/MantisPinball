#!/usr/bin/env python3
"""Draws the PINMANTIS wordmark as a dot-matrix display, using the same 5x7
font the game's DMD uses (tools/fontgen.py). Writes website/img/wordmark.svg."""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from fontgen import DMD  # noqa: E402

TEXT = "PINMANTIS"
PITCH = 10
PAD = 2
cols = len(TEXT) * 6 - 1 + PAD * 2
rows = 7 + PAD * 2
lit = []
x0 = PAD
for ch in TEXT:
    for r, line in enumerate(DMD[ch]):
        for c, v in enumerate(line):
            if v == "#":
                lit.append((x0 + c, PAD + r))
    x0 += 6
W, H = cols * PITCH, rows * PITCH
out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img" aria-label="PINMANTIS">',
       "<style>",
       ".l{fill:#00FF00;filter:url(#g)}",
       "</style>",
       '<defs><filter id="g" x="-50%" y="-50%" width="200%" height="200%">'
       '<feGaussianBlur stdDeviation="2.2" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter>'
       f'<pattern id="d" width="{PITCH}" height="{PITCH}" patternUnits="userSpaceOnUse">'
       f'<circle cx="{PITCH/2}" cy="{PITCH/2}" r="3.1" fill="#232323"/></pattern></defs>',
       f'<rect width="{W}" height="{H}" fill="url(#d)"/>']
for (c, r) in lit:
    out.append(f'<circle class="l" cx="{c*PITCH+PITCH/2}" cy="{r*PITCH+PITCH/2}" r="3.6"/>')
out.append("</svg>")
path = os.path.join(ROOT, "website", "img", "wordmark.svg")
with open(path, "w") as f:
    f.write("".join(out))
print("wordmark.svg", W, H, len(lit), "lit dots")
