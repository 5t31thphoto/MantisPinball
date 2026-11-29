#!/usr/bin/env python3
"""PINMANTIS font generator.

Builds antialiased 4bpp glyph atlases from TTF files into src/gen/fonts.h,
plus the hand-drawn 5x7 dot-matrix font used by the on-screen DMD.

    python3 tools/fontgen.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "gen", "fonts.h")

GF = "/usr/share/fonts/truetype/google-fonts"
FONTS = [
    # c name, ttf, px size
    ("FONT_SMALL", f"{GF}/Poppins-Medium.ttf", 11),
    ("FONT_UI", f"{GF}/Poppins-Bold.ttf", 14),
    ("FONT_TITLE", f"{GF}/Poppins-Bold.ttf", 22),
    ("FONT_BIG", f"{GF}/ofl/anton/Anton-Regular.ttf", 30),
]
FIRST, LAST = 32, 126


def find_anton():
    for root, _, files in os.walk(GF):
        for f in files:
            if f.lower().startswith("anton") and f.endswith(".ttf"):
                return os.path.join(root, f)
    return f"{GF}/Poppins-Bold.ttf"


def build_font(cname, path, size):
    if not os.path.exists(path):
        path = find_anton()
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    line_h = ascent + descent
    bits = bytearray()
    infos = []
    for code in range(FIRST, LAST + 1):
        ch = chr(code)
        adv = int(round(font.getlength(ch)))
        bbox = font.getbbox(ch)  # relative to origin at top of ascent
        if bbox is None or bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
            infos.append((len(bits), 0, 0, 0, 0, adv))
            continue
        x0, y0, x1, y1 = bbox
        w, h = x1 - x0, y1 - y0
        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255)
        px = img.load()
        off = len(bits)
        nib = []
        for yy in range(h):
            for xx in range(w):
                nib.append(min(15, (px[xx, yy] + 8) // 17))
        if len(nib) & 1:
            nib.append(0)
        for i in range(0, len(nib), 2):
            bits.append((nib[i] << 4) | nib[i + 1])
        infos.append((off, w, h, x0, y0, adv))
    lines = [f"// {os.path.basename(path)} {size}px, 4bpp\n"]
    lines.append(f"static const uint8_t {cname}_bits[{len(bits)}] PROGMEM = {{\n")
    for i in range(0, len(bits), 24):
        lines.append("  " + ",".join(f"0x{b:02x}" for b in bits[i:i + 24]) + ",\n")
    lines.append("};\n")
    lines.append(f"static const GlyphInfo {cname}_glyphs[{len(infos)}] PROGMEM = {{\n")
    for (off, w, h, xo, yo, adv) in infos:
        lines.append(f"  {{{off},{w},{h},{xo},{yo},{adv}}},\n")
    lines.append("};\n")
    lines.append(
        f"static const FontData {cname} = {{ {cname}_bits, {cname}_glyphs, {FIRST}, {LAST}, {line_h}, {ascent} }};\n\n")
    return "".join(lines), len(bits)


# 5x7 dot-matrix glyphs ('#' = lit). Columns are 5 wide.
DMD = {
    ' ': ["     "] * 7,
    '0': [" ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### "],
    '1': ["  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "],
    '2': [" ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####"],
    '3': ["#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### "],
    '4': ["   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # "],
    '5': ["#####", "#    ", "#### ", "    #", "    #", "#   #", " ### "],
    '6': ["  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### "],
    '7': ["#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   "],
    '8': [" ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### "],
    '9': [" ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  "],
    'A': [" ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"],
    'B': ["#### ", "#   #", "#   #", "#### ", "#   #", "#   #", "#### "],
    'C': [" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "],
    'D': ["#### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#### "],
    'E': ["#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####"],
    'F': ["#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#    "],
    'G': [" ### ", "#   #", "#    ", "# ###", "#   #", "#   #", " ####"],
    'H': ["#   #", "#   #", "#   #", "#####", "#   #", "#   #", "#   #"],
    'I': [" ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### "],
    'J': ["  ###", "   # ", "   # ", "   # ", "   # ", "#  # ", " ##  "],
    'K': ["#   #", "#  # ", "# #  ", "##   ", "# #  ", "#  # ", "#   #"],
    'L': ["#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####"],
    'M': ["#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #"],
    'N': ["#   #", "#   #", "##  #", "# # #", "#  ##", "#   #", "#   #"],
    'O': [" ### ", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "],
    'P': ["#### ", "#   #", "#   #", "#### ", "#    ", "#    ", "#    "],
    'Q': [" ### ", "#   #", "#   #", "#   #", "# # #", "#  # ", " ## #"],
    'R': ["#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #"],
    'S': [" ####", "#    ", "#    ", " ### ", "    #", "    #", "#### "],
    'T': ["#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  "],
    'U': ["#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### "],
    'V': ["#   #", "#   #", "#   #", "#   #", "#   #", " # # ", "  #  "],
    'W': ["#   #", "#   #", "#   #", "# # #", "# # #", "# # #", " # # "],
    'X': ["#   #", "#   #", " # # ", "  #  ", " # # ", "#   #", "#   #"],
    'Y': ["#   #", "#   #", " # # ", "  #  ", "  #  ", "  #  ", "  #  "],
    'Z': ["#####", "    #", "   # ", "  #  ", " #   ", "#    ", "#####"],
    '!': ["  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "],
    '?': [" ### ", "#   #", "    #", "   # ", "  #  ", "     ", "  #  "],
    '.': ["     ", "     ", "     ", "     ", "     ", " ##  ", " ##  "],
    ',': ["     ", "     ", "     ", "     ", " ##  ", "  #  ", " #   "],
    ':': ["     ", " ##  ", " ##  ", "     ", " ##  ", " ##  ", "     "],
    '-': ["     ", "     ", "     ", "#####", "     ", "     ", "     "],
    '+': ["     ", "  #  ", "  #  ", "#####", "  #  ", "  #  ", "     "],
    'x': ["     ", "     ", "#   #", " # # ", "  #  ", " # # ", "#   #"],
    '/': ["    #", "    #", "   # ", "  #  ", " #   ", "#    ", "#    "],
    '\'': ["  #  ", "  #  ", " #   ", "     ", "     ", "     ", "     "],
    '&': [" ##  ", "#  # ", "# #  ", " #   ", "# # #", "#  # ", " ## #"],
    '#': [" # # ", " # # ", "#####", " # # ", "#####", " # # ", " # # "],
    '%': ["##   ", "##  #", "   # ", "  #  ", " #   ", "#  ##", "   ##"],
    '*': ["     ", "  #  ", "# # #", " ### ", "# # #", "  #  ", "     "],
    '<': ["   # ", "  #  ", " #   ", "#    ", " #   ", "  #  ", "   # "],
    '>': [" #   ", "  #  ", "   # ", "    #", "   # ", "  #  ", " #   "],
    '=': ["     ", "     ", "#####", "     ", "#####", "     ", "     "],
    '(': ["   # ", "  #  ", " #   ", " #   ", " #   ", "  #  ", "   # "],
    ')': [" #   ", "  #  ", "   # ", "   # ", "   # ", "  #  ", " #   "],
}


def build_dmd():
    out = ["// 5x7 DMD font, ASCII 32..90; each glyph = 7 rows, low 5 bits, bit4 = leftmost\n"]
    out.append("static const uint8_t DMD_FONT[59][7] PROGMEM = {\n")
    for code in range(32, 91):
        ch = chr(code)
        rows = DMD.get(ch, DMD['?'] if ch not in DMD else DMD[ch])
        assert len(rows) == 7 and all(len(r) == 5 for r in rows), ch
        vals = []
        for r in rows:
            v = 0
            for i, c in enumerate(r):
                if c == '#':
                    v |= 1 << (4 - i)
            vals.append(v)
        out.append("  {" + ",".join(f"0x{v:02x}" for v in vals) + f"}}, // '{ch}'\n")
    out.append("};\n")
    # lower-case 'x' handled in code (maps to multiply glyph)
    xr = DMD['x']
    v = [sum(1 << (4 - i) for i, c in enumerate(r) if c == '#') for r in xr]
    out.append("static const uint8_t DMD_GLYPH_X[7] PROGMEM = {" + ",".join(f"0x{a:02x}" for a in v) + "};\n")
    return "".join(out)


def main():
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    parts = ["// generated by tools/fontgen.py - do not edit\n#pragma once\n",
             "#include \"../engine/font_types.h\"\n\n"]
    total = 0
    for cname, path, size in FONTS:
        s, n = build_font(cname, path, size)
        parts.append(s)
        total += n
    parts.append(build_dmd())
    with open(OUT, "w") as f:
        f.write("".join(parts))
    print("fonts.h written,", total, "bytes of glyph bits")


if __name__ == "__main__":
    main()
