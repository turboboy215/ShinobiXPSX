#!/usr/bin/env python3
"""The memory card icon of the Shinobi-X PS1 port.

usage: python make_icon.py <ICON.PNG> <ICON.H>

ICON.PNG has 1 to 3 pictures of 16 x 16 pixels side by side, with up to 16 colours. The first colour
is see-through. The PlayStation's memory card screen shows them one after another. Change the picture
as you like, run this, and compile the program again."""
import sys
from PIL import Image

def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    im = Image.open(sys.argv[1])
    if im.mode != "P" or im.height != 16 or im.width not in (16, 32, 48):
        sys.exit("The picture must be 16, 32 or 48 pixels wide, 16 high, and have a palette (16 colours).")
    px = im.load()
    n = im.width // 16
    if max(px[x, y] for y in range(16) for x in range(im.width)) > 15:
        sys.exit("Only 16 colours are possible.")
    pal = (im.getpalette() + [0] * 48)[:48]
    colours = [0] + [(pal[i * 3] >> 3 | pal[i * 3 + 1] >> 3 << 5 | pal[i * 3 + 2] >> 3 << 10) or 0x0421 for i in range(1, 16)]
    out = ["/* ICON.H - made by tools\\make_icon.py from ICON\\ICON.PNG. The first colour is see-through */",
           "#define ICON_PICTURES\t%d" % n, "", "static u_short icon_colours[16] =", "{"]
    out += ["\t" + ", ".join("0x%04x" % c for c in colours[i:i + 8]) + ("," if i == 0 else "") for i in (0, 8)] + ["};", ""]
    out += ["/* two pixels in a byte, the left one is the lower half */", "static u_char icon_pictures[ICON_PICTURES][128] =", "{"]
    for k in range(n):
        out.append("\t{")
        for y in range(16):
            row = [px[k * 16 + x, y] | px[k * 16 + x + 1, y] << 4 for x in range(0, 16, 2)]
            out.append("\t\t" + ", ".join("0x%02x" % v for v in row) + ("," if y < 15 else ""))
        out.append("\t}" + ("," if k < n - 1 else ""))
    out.append("};")
    with open(sys.argv[2], "w", newline="") as f:
        f.write("\r\n".join(out) + "\r\n")
    print("%s: %d pictures" % (sys.argv[2], n))

if __name__ == "__main__":
    main()
