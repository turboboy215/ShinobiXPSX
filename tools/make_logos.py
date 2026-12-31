#!/usr/bin/env python3
"""The pictures that are shown once when the game starts, before the SEGA logo.

usage: python make_logos.py <folder with LOGO1.PNG, LOGO2.PNG> <output folder>

Each picture must be 320 x 240. Writes LOGOS.DAT, which looks like MENU.DAT (see make_ps1_menu.py).
Video memory: the first picture is at 512,0 and the second one at 512,256, with 15 bits for a pixel.
"""
import os, struct, sys
import numpy as np
from PIL import Image

SECTOR = 2048

def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    _, folder, out = sys.argv
    table, data = b"", b""
    for i in range(2):
        name = os.path.join(folder, "LOGO%d.PNG" % (i + 1))
        im = Image.open(name).convert("RGB")
        if im.size != (320, 240):
            sys.exit("%s is %d x %d, it must be 320 x 240" % ((name,) + im.size))
        c = (np.asarray(im).astype(int) * 31 + 127) // 255                   # 8 bits to 5
        im = (c[:, :, 0] | c[:, :, 1] << 5 | c[:, :, 2] << 10 | 0x8000).astype("<u2")
        for y in range(0, 240, 96):                                          # PICTURE_BYTES in STAGE.C
            part = im[y:y + 96]
            table += struct.pack("<4HI", 512, i * 256 + y, 320, len(part), 1 + len(data) // SECTOR)
            b = part.tobytes()
            data += b + bytes(-len(b) % SECTOR)
    head = struct.pack("<4sHHII", b"PIC1", 6, 0, 0, 0) + table
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "LOGOS.DAT"), "wb") as f:
        f.write(head + bytes(SECTOR - len(head)) + data)
    print("LOGOS.DAT: 2 pictures, %d KB" % ((SECTOR + len(data)) // 1024))

if __name__ == "__main__":
    main()
