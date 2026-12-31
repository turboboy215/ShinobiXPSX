#!/usr/bin/env python3
"""Step 8 of the Shinobi-X PS1 port: the pictures of the first screens.

usage: python make_ps1_menu.py <extracted folder> <converted folder> <output folder>
       (run unpack_assets.py first)

Writes MENU.DAT: the logo, the title, the options menu, its letters, "now loading", "stage clear"
and the staff roll. Writes DEMOS.DAT too: the buttons of the five demos after the title.
The first sector has the magic "PIC1", how many pictures there are, and a table like that of a .STG
file. Video memory: the title picture is at 512,0, the background of the options at 512,256, and
the small pictures share the 4-bit page at 960,0. Their colours are in its last lines.
The original has a letter for each button of the Saturn's controller; here there are the
PlayStation's four signs instead, drawn by this program.
"""
import sys, os, struct
import numpy as np
from lzss import unpack

SECTOR, B = 2048, 0x06040000
LOGO, LOGO_TABLE = 0x06084776, 0x060871BC            # in DIRECTOR.PPB
FONT, FONT_COLOURS = 0x060440A8, 0x060444BA
TITLE_TABLE, TITLE_COLOURS = 0x0608733C, 0x060872BC
CLEAR_TABLE, CLEAR_COLOURS = 0x06087460, 0x06087420   # "stage clear": nine numbers, the words, the picture
CREDIT, CREDIT_TABLE, CREDIT_COLOURS = 0x06087538, 0x060874DC, 0x060874BC
STAFF_TABLE, STAFF_COLOURS = 0x06087CBC, 0x06087C9C   # 63 lines, 320 wide
LOADING, LOADING_COLOURS = 0x060DA9F4, 0x060DB0C2    # in SHINOBI.PPB

def words(d, a, n):
    return struct.unpack_from(">%dH" % n, d, a - B)

def table(d, a):
    n, = struct.unpack_from(">I", d, a - B)
    return [(o * 32, w * 8, h) for o, _, _, w, h in (struct.unpack_from(">HHHBB", d, a - B + 4 + 8 * i) for i in range(n))]

def four(b, w, h):
    d = np.frombuffer(b[:w * h // 2], np.uint8)
    return np.stack([d >> 4, d & 15], 1).reshape(h, w)

def full(b, w=320, h=224):
    return (np.frombuffer(b[:w * h * 2], ">u2").reshape(h, w) | 0x8000).astype("<u2")

def signs():
    """square, cross, circle, triangle: 12 x 12 pixels with soft edges, colours 1-3 of 4 each"""
    y, x = np.mgrid[0:48, 0:48] / 4 - 5.9
    line = lambda d: np.abs(d) < .95
    r = np.hypot(x, y)
    square = np.abs(np.maximum(np.abs(x), np.abs(y)) - 4.2) < .85
    cross = (line(x - y) | line(x + y)) & (np.maximum(np.abs(x), np.abs(y)) < 4.9) & True
    circle = np.abs(r - 4.5) < .85
    edge = np.maximum.reduce([y - 3.6, (-y - 5.2 + 1.9 * np.abs(x)) / 2.15])
    triangle = np.abs(edge) < .8
    out = []
    for i, s in enumerate((square, cross, circle, triangle)):
        soft = s.reshape(12, 4, 12, 4).mean((1, 3))
        level = np.where(soft > .72, 3, np.where(soft > .4, 2, np.where(soft > .15, 1, 0)))
        out.append(np.where(level > 0, level + i * 3, 0).astype(np.uint8))
    return out
SIGN_COLOURS = [(250, 130, 200), (120, 160, 255), (255, 90, 90), (80, 220, 170)]

def load_game(page):
    """LOAD GAME for the title menu, when the program can save. The original has no such words, so LOAD
    is taken out of NOW LOADING and made smaller, and GAME comes from GAME START"""
    y, x = np.mgrid[0:19, 0:66]
    load = np.where((x < np.minimum(65, 68.5 - y * .5)) & (x > 4), page[80:99, 56:122], 0) / 15
    high, wide = 11, 38
    big = load.repeat(high, 0).repeat(wide, 1)         # each new pixel is the average of what it covers
    small = big.reshape(high, 19, wide, 66).mean((1, 3))
    out = np.zeros((12, 80), np.uint8)
    out[:11, :wide] = np.where(small > .12, np.clip(np.rint(15 - 14.6 * small), 1, 15), 0)   # 1 is the brightest colour
    out[:, 43:80] = page[32:44, 48:85]
    return out

# Recorded play for 7-1, 2-1, 3-1, 4-1 and 5-1: pairs of buttons and how many ticks
DEMOS = (0x060CA800, 0x060CA9D8, 0x060CAC60, 0x060CAE40, 0x060CB004)
# the Saturn's buttons (control type 1) to the PlayStation's. 1, 2 and 4 = sword, jump, shuriken
DEMO_KEYS = ((0x1000, 0x1000), (0x2000, 0x4000), (0x4000, 0x8000), (0x8000, 0x2000), (0x0100, 1), (0x0200, 2), (0x0400, 4))


def demos(game, name):
    data = b""
    for a in DEMOS:
        a -= 0x06040000
        one, ticks = b"", 0
        while ticks != 0xFFFF:
            keys, ticks = struct.unpack_from(">HH", game, a)
            a += 4
            one += struct.pack("<HH", sum(new for old, new in DEMO_KEYS if keys & old), ticks)
        data += one.ljust(2048, b"\0")
    open(name, "wb").write(data)
    print("DEMOS.DAT:", len(DEMOS), "demos")


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    _, conv, out = sys.argv[1:]
    raw = lambda n: open(os.path.join(conv, "raw", n), "rb").read()
    menu, game, title = raw("DIRECTOR.PPB"), raw("SHINOBI.PPB"), raw("TITLE.PBC")
    page = np.zeros((256, 256), np.uint8)
    def put(im, x, y):
        page[y:y + im.shape[0], x:x + im.shape[1]] = im
    font = unpack(menu[FONT - B:])[0]
    for i in range(39):                              # 0-9 A-Z . : -
        put(four(font[i * 64:], 8, 16), i % 32 * 8, i // 32 * 16)
    parts = title_parts = table(menu, TITLE_TABLE)
    for k, x, y in ((2, 0, 32), (3, 48, 32), (4, 136, 32), (5, 0, 48), (6, 0, 64)):       # knife, GAME START, OPTIONS, the heading, PRESS START
        o, w, h = parts[k]
        put(four(title[o:], w, h), x, y)
    put(four(unpack(game[LOADING - B:])[0], 200, 19), 0, 80)
    for i, s in enumerate(signs()):
        put(s, 128 + i * 16, 16)
    put(load_game(page), 0, 140)
    credit, parts = unpack(menu[CREDIT - B:])[0], table(menu, CREDIT_TABLE)
    put(four(credit[parts[10][0]:], 112, 16), 0, 104)        # CREDIT-
    for i in range(10):
        put(four(credit[parts[i][0]:], 16, 16), i * 16, 120)
    colours = [list(words(menu, TITLE_COLOURS + 32 * i, 16)) for i in range(4)]
    colours += [list(words(menu, FONT_COLOURS + 32 * i, 16)) for i in range(2)] + [list(words(game, LOADING_COLOURS, 16))]
    buttons = [0]
    for c in SIGN_COLOURS:
        for part in (.35, .7, 1):
            r, g, b = (int(v * part) >> 3 for v in c)
            buttons.append(b << 10 | g << 5 | r)
    colours.append((buttons + [0] * 16)[:16])
    colours.append(list(words(menu, CREDIT_COLOURS, 16)))
    colours += [list(words(menu, CLEAR_COLOURS + 32 * i, 16)) for i in range(2)]
    vram = (page[:, ::4] | page[:, 1::4] << 4 | page[:, 2::4].astype(np.uint16) << 8 | page[:, 3::4].astype(np.uint16) << 12).astype("<u2")
    for i, c in enumerate(colours):                  # colour 0 is transparent, and other blacks must not be
        vram[240 + i // 4, i % 4 * 16:i % 4 * 16 + 16] = [0] + [v | 0x8000 for v in c[1:]]
    pictures = [(960, 0, vram)]
    for x, y, b in ((0, 8, unpack(menu[LOGO - B:])[0]), (0, 264, unpack(menu[LOGO - B:])[0]), (512, 0, title[title_parts[0][0]:]), (512, 256, title[title_parts[1][0]:])):
        im = full(b)
        pictures += [(x, y + i, im[i:i + 96]) for i in range(0, 224, 96)]               # PICTURE_BYTES in STAGE.C
    # "stage clear": 128 x 240 at 832,0 with 4 bits for a pixel. The words at the top, then the numbers
    clear, parts = raw("STGCLEAR.PBC"), table(menu, CLEAR_TABLE)
    sheet = np.zeros((240, 512), np.uint8)
    for (o, w, h), (x, y) in zip([parts[9]] + parts[:9], [(0, 0)] + [(i % 8 * 64, 64 + i // 8 * 88) for i in range(9)]):
        sheet[y:y + h, x:x + w] = four(clear[o:], w, h)
    pictures.append((832, 0, (sheet[:, ::4] | sheet[:, 1::4] << 4 | sheet[:, 2::4].astype(np.uint16) << 8 | sheet[:, 3::4].astype(np.uint16) << 12).astype("<u2")))
    im = full(clear[parts[10][0]:])
    pictures += [(512, i, im[i:i + 96]) for i in range(0, 224, 96)]
    # the staff roll: ten lines below each other. Its colours are under the first ten
    staff, parts = raw("STAFFROL.PBC"), table(menu, STAFF_TABLE)
    for c in range(0, 63, 10):
        sheet = np.concatenate([four(staff[o:], w, h) for o, w, h in parts[c:c + 10]])
        im = (sheet[:, ::4] | sheet[:, 1::4] << 4 | sheet[:, 2::4].astype(np.uint16) << 8 | sheet[:, 3::4].astype(np.uint16) << 12).astype("<u2")
        if not c:
            im = np.concatenate([im, np.zeros((1, 80), "<u2")])
            im[240, :16] = [0] + [v | 0x8000 for v in words(menu, STAFF_COLOURS, 16)[1:]]
        pictures.append((512 + c // 10 % 4 * 128, c // 40 * 256, im))
    demos(raw("SHINOBI.PPB"), os.path.join(out, "DEMOS.DAT"))
    sector, tab, data = 1, b"", b""
    for x, y, im in pictures:
        tab += struct.pack("<4HI", x, y, im.shape[1], im.shape[0], sector + len(data) // SECTOR)
        d = im.tobytes()
        data += d + bytes(-len(d) % SECTOR)
    head = struct.pack("<4sHHII", b"PIC1", len(pictures), 0, 0, 0) + tab
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "MENU.DAT"), "wb") as f:
        f.write(head + bytes(SECTOR - len(head)) + data)
    print("MENU.DAT: %d pictures, %d KB" % (len(pictures), (SECTOR + len(data)) // 1024))

if __name__ == "__main__":
    main()
