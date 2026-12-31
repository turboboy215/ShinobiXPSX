#!/usr/bin/env python3
"""Step 4 of the Shinobi-X PS1 port: write the files the PlayStation program loads.

usage: python make_ps1_data.py <extracted folder> <converted folder> <output folder> [stage, e.g. 1_1]
       (run unpack_assets.py and convert_sprites.py first)

Writes:  STxx.STG   one stage: video memory pictures, maps, collision, enemy sprites
         HERO.SPR   the hero's frame and animation tables
         HERO.DAT   the hero's frames, still LZSS packed, unpacked one at a time on the PS1
         MAGIC.SPR  the pictures of the magic, packed the same way, and their colours

Video memory (1024 x 512, 16-bit units)
  x 0-319      two 320 x 240 pictures at y 0 and y 256; colour tables below the first one:
               y 240-242 the layers, 243 the hero, 244-249 sprites, 250-252 the magic, 254-255 bosses
  x 320-959    five columns of two 8-bit pages (256 x 256): tiles first, then sprites
  x 960-1023   top: two 128 x 128 slots for the hero.  bottom: one 4-bit page
"""
import sys, os, glob, json, struct
import numpy as np
import sh2, convert_sprites as cs
from vrampack import pack
from lzss import unpack

STAGES = cs.STAGES
SECTOR = 2048

def page_xy(p):
    """8-bit page number -> video memory position"""
    return 320 + 128 * (p // 2), 256 * (p % 2)

def tpage(x, y, bpp):
    return (x // 64) | (y // 256) << 4 | (1 if bpp == 8 else 0) << 7

def clut_id(x, y):
    return y << 6 | x >> 4

def ps1_colour(v, first):
    if first:
        return 0                                 # colour 0 is transparent
    return v & 0x7FFF | 0x8000                   # bit 15: may be drawn see-through; also keeps black from vanishing

def pad(b, n):
    return bytes(b) + bytes(-len(b) % n)

# ---- sprites ------------------------------------------------------------------

def load_set(conv, name):
    folder = os.path.join(conv, "sprites", name)
    with open(os.path.join(folder, "SPRITE.JSON")) as f:
        info = json.load(f)
    with open(os.path.join(folder, "TEXTURES.BIN"), "rb") as f:
        blob = f.read()
    pics = {}
    for k, t in info["textures"].items():
        d = np.frombuffer(blob, np.uint8, t["w"] * t["h"] * t["bpp"] // 8, t["offset"])
        if t["bpp"] == 4:
            d = np.stack([d >> 4, d & 15], 1).ravel()
        pics[int(k)] = (d.reshape(t["h"], t["w"]), t["bpp"])
    return info, pics

CLUTS = 14                                       # colour variations of a set, SPRITES.clut in DATAFMT.H
OPS = {v: k for k, v in cs.COMMANDS.items()}

def sprite_file(ntex, tex, frames, anims, cluts, boxes=()):
    """tex: 16 bytes each: tpage, u, v, w, h, trim x, trim y, full w, full h, 0, 0"""
    parts, index, steps, aindex, areas = [], [], [], [], []
    for i, f in enumerate(frames):
        b = boxes[i] if i < len(boxes) else []
        index.append((len(parts), len(areas), len(f), len(b), 0))
        parts += f
        areas += b
    for a in anims:
        aindex.append((len(steps), len(a)))
        for s in a:
            if isinstance(s[0], str):
                if s[0] == "blank": op = 0xEFFF
                elif s[0].startswith("op_"): op = int(s[0][3:], 16)
                else: op = OPS[s[0]] << 8
            else:
                op = s[0] | (s[2] << 14 if len(s) > 2 else 0)     # bits 14, 15: may turn, moves by itself
            steps.append((op, s[1]))
    body = []
    body.append(b"".join(struct.pack("<HBBBBBBBBHI", *tex.get(i, (0,) * 11)) for i in range(ntex)))
    body.append(b"".join(struct.pack("<HHBBH", *i) for i in index))
    body.append(b"".join(struct.pack("<HhhH", *p) for p in parts))
    body.append(b"".join(struct.pack("<HH", *i) for i in aindex))
    body.append(b"".join(struct.pack("<HH", *s) for s in steps))
    body.append(b"".join(struct.pack("<5h", *k) for k in areas))
    head = 4 * 2 + 6 * 4 + CLUTS * 2
    offs, at = [], head
    for b in body:
        offs.append(at)
        at += len(pad(b, 4))
    out = struct.pack("<4H6I%dH" % CLUTS, ntex, len(frames), len(anims), len(cluts), *offs, *(cluts + [0] * CLUTS)[:CLUTS])
    return out + b"".join(pad(b, 4) for b in body)

def hero(src, conv, out):
    info, pics = load_set(conv, "PLAYER")
    P = sh2.P
    recs = [cs.u(cs.PLAYER_FRAMES + 8 * i) for i in range(507)]
    with open(os.path.join(src, "files", "SHOU.CHR"), "rb") as f:
        packed = f.read()
    blocks, where = bytearray(), {}
    for a in sorted({recs[i] for i in pics}):
        # The flags and copy words become little-endian. Literal words are pixels
        # and keep their byte order, so the unpacked picture is ready for the GPU.
        n = (struct.unpack_from(">I", packed, a)[0] & 0x7FFFFFFF) + 1
        o, p, done = bytearray(struct.pack("<I", n)), a + 4, 0
        while done < n:
            flags, = struct.unpack_from(">H", packed, p)
            o += struct.pack("<H", flags)
            p += 2
            for bit in range(15, -1, -1):
                if done >= n:
                    break
                if flags >> bit & 1:
                    o += packed[p:p + 2]
                    done += 1
                else:
                    w, = struct.unpack_from(">H", packed, p)
                    o += struct.pack("<H", w)
                    done += (w & 15) + 3
                p += 2
        where[a] = len(blocks)
        blocks += pad(o, 4)
    table = b"".join(struct.pack("<I", 507 * 4 + where[recs[i]] if i in pics else 0) for i in range(507))
    tex = {i: (0, 0, 0, im.shape[1], im.shape[0], 0, 0, im.shape[1], im.shape[0], 0, 0) for i, (im, _) in pics.items()}
    frames = [[p for p in f] for f in info["frames"]]
    with open(os.path.join(out, "HERO.DAT"), "wb") as f:
        f.write(pad(table + blocks, SECTOR))
    spr = sprite_file(507, tex, frames, info["animations"], [clut_id(0, 243)],
                      cs.read_boxes(0x060A5314, len(frames)))
    with open(os.path.join(out, "HERO.SPR"), "wb") as f:
        f.write(pad(spr, SECTOR))
    print("hero: %d KB packed frames, %d KB tables" % (len(table + blocks) // 1024, len(spr) // 1024))
    return info["palettes"][0]["bgr555"]

# ---- magic --------------------------------------------------------------------

def pack_words(data):
    """The same LZSS as the hero's pictures, but made here: 16 flags, then for each one a plain
    word (1), or how far back to copy from (12 bits) and how many words less 3 (4 bits)"""
    w = [data[i:i + 2] for i in range(0, len(data), 2)]
    seen, items, i = {}, [], 0
    while i < len(w):
        key, best, back = b"".join(w[i:i + 3]), 0, 0
        for j in reversed(seen.get(key, [])[-64:]):
            if i - j > 4095:
                break
            n = 3
            while n < 18 and i + n < len(w) and w[j + n] == w[i + n]:
                n += 1
            if n > best:
                best, back = n, i - j
        n = best if best >= 3 else 1
        items.append(struct.pack("<H", back << 4 | n - 3) if n > 1 else w[i])
        items[-1] = (n == 1, items[-1])
        for k in range(i, i + n):
            seen.setdefault(b"".join(w[k:k + 3]), []).append(k)
        i += n
    out = bytearray(struct.pack("<I", len(w)))
    for i in range(0, len(items), 16):
        part = items[i:i + 16]
        out += struct.pack("<H", sum(plain << 15 - k for k, (plain, _) in enumerate(part)))
        out += b"".join(b for _, b in part)
    return pad(out, 4)

# file or place in the program, table of its pictures, frames, colours
MAGIC = (("ZIRYU.PBC", 0x060D81DC, 0x060AE3D4, 0x060D8218),      # his own: the dragon in the clouds
         ("BISYAMON.PBC", 0x060D84AC, 0x060AE512, 0x060D84E0),   # the god who sets his sword on fire
         (0x060CC668, 0x060CE712, 0x060A8B78, 0x060CC568))       # the flame that follows every slash
HOT_COLOURS = 0x060CC368                         # the hero, while his sword burns
SHADOW = 171, -29, -72                           # what is left behind when the shield stops something
TEX_PACKED, TEX_SLOT = 0x80000000, 0x40000000    # DATAFMT.H
RAM_PLACE = 896, 256                             # RAM_X, RAM_Y in SPRITE.C: 64 x 256

def magic(conv, out):
    pics, frames, boxes, starts, colours = {}, [], [], [], []
    for name, table, bank, pal in MAGIC:
        if isinstance(name, str):
            with open(os.path.join(conv, "raw", name), "rb") as f:
                raw = f.read()
        else:
            raw = unpack(sh2.P[name - 0x06040000:table - 0x06040000])[0]
        starts.append(len(frames))
        first, n = len(pics), cs.u(table)
        for i in range(n):
            at, _, _, w, h = struct.unpack_from(">HHHBB", sh2.P, table - 0x06040000 + 4 + 8 * i)
            pics[first + i] = np.frombuffer(raw, np.uint8, w * 8 * h, at * 32).reshape(h, w * 8)
        f = [f for f in cs.read_frames(bank) if all(p[0] < n for p in f)]
        frames += [[[p[0] + first] + list(p[1:]) for p in x] for x in f]
        boxes += cs.read_boxes(bank, len(f))
        colours.append([cs.u(pal + 2 * c, 2) for c in range(128)])
    starts.append(len(frames))
    frames.append([[len(pics), SHADOW[1], SHADOW[2], 0]])
    boxes.append([])
    pics[len(pics)] = load_set(conv, "PLAYER")[1][SHADOW[0]][0]
    tex, blob, where = {}, b"", {}
    for i, im in pics.items():
        x0, y0, x1, y1 = used_area(im)
        cut = im[y0:y1, x0:x1]
        cut = np.pad(cut, ((0, 0), (0, -cut.shape[1] % 4))).astype(np.uint8)
        where[i] = len(blob)
        blob += pack_words(cut.tobytes())
        # the big ones go to the half of the hero's place that he does not need during the magic
        big = TEX_SLOT if cut.shape[0] * cut.shape[1] > 9000 and i != starts[2] + 1 and i < len(pics) - 3 else 0
        tex[i] = (tpage(*((960, 0) if big else RAM_PLACE), 8), 0, 0, x1 - x0, y1 - y0, x0, y0, im.shape[1], im.shape[0], cut.shape[1], TEX_PACKED | big)
    cluts = [clut_id(0, 252), clut_id(0, 252), clut_id(128, 252)]
    anims = [[[s, 0xFFFF]] for s in range(len(frames))]
    make = lambda: sprite_file(len(pics), tex, frames, anims, cluts, boxes)
    size = len(make())
    for i in tex:
        tex[i] = tex[i][:10] + (tex[i][10] | size + where[i],)
    spr = make() + blob
    # the colours: his 256 while the sword burns, then 128 for each of the three
    hot = [ps1_colour(cs.u(HOT_COLOURS + 2 * c, 2), c == 0) for c in range(256)]
    rest = [ps1_colour(v, c == 0) for p in colours for c, v in enumerate(p)]
    whole = struct.pack("<I", 4 + 2 * (256 + 3 * 128)) + struct.pack("<640H", *hot, *rest) + spr
    with open(os.path.join(out, "MAGIC.SPR"), "wb") as f:
        f.write(pad(whole, SECTOR))
    print("magic: %d pictures, %d KB" % (len(pics), len(whole) // 1024), "first frames", starts)

# ---- fighting -----------------------------------------------------------------

STAR_SPEEDS = 0x060C0944                         # of the enemies' shurikens, one for each stage
PLACES = 0x060D11E4                              # where enemies and objects wait, one list for each stage
SPARKS, SMOKE = 0x060ACC08, 0x060ACDE6           # two more frame banks that use the shared textures
SPARK_ANIMS, STAR_ANIMS = 0x060D3158, 0x060D3058
ITEM_ANIMS = 0x060D81B0                          # number 10 is the explosion of the bomb

# ---- objects ------------------------------------------------------------------

STARTS, START_AREAS = 0x060A8E7C, 0x060A8F9C     # where the hero begins, and what he has to reach for the 2nd and 3rd
CRATE = (0x3F8, 0x3FA, 0x3FC, 0x3FE)             # the four tiles of a crate

# These come from the program, not from a table: the hit areas and animations of a stage's
# objects, their colours (in the order of the CL_ names in OBJECT.C), the drifting bands of the
# furthest layer (lines, speed, how much they move with the camera: 256 = all), from where the
# camera does not go back, from where the hero runs to the end by himself, and the area that ends
# the stage. A colour is a palette of 16 (0-47), or "L0" or "L2" for all 256 of a layer,
# or where 16 colours are in the program.
# flicker: another 256 colours for the furthest layer, shown on three of every four ticks.
# drift_layer: the layer with the bands, if it is not the furthest one. It also goes around. 3 = none does.
# boss: his enemy number, and three times 256 colours: as usual, when he comes and goes, and in the dark.
# lights: rows of 256 colours that the program changes those of the layers to: where each part of a row
# is, and how many.
# ram: an enemy whose pictures stay in main memory, because video memory is full. The program copies
# them when they are needed. Only those of the animations in ram_anims are in video memory all the time.
# whole: the program draws single pictures of these objects, so they must not be cut up.
# go_signs: three more effects, GO with an arrow.
# more_steps: animations with a second part behind their end. The program jumps into it.
# ground: which layer he stands on, if it is not the first.
# leaves: a layer in front of him that is not ground, but its solid parts are where the sword makes leaves fly.
# other_tiles: tiles of the first layer that the program puts into the map later: the first, and how many.
# enemy_steps: an enemy, one of his animations, and how many steps behind its end the program jumps into.
# nudge: an enemy, a frame, and one part of it that is a line too high. Only a see-through picture shows it.
# whole_row: an enemy with 256 colours and nothing else.
# koryu: the enemy with 256 colours and 16 more.
# go_signs: True = the three GO signs, or which three animations.   muzzle: the flash of a gun is needed.
# own_colours: an enemy with 256 colours, and 128 more for his smoke and blood.
# He has two sets of pictures, and the program swaps them when he dies. Here they are one set.
# dancer: an enemy with 256 colours, whose 4-bit pictures use the last three 16s of them, and 16 more.
# behind: layers whose front tiles still are behind the sprites.
# rails: which tiles are level rails, and which ones slope (up to the right if they are mirrored). They are not
# solid. The program finds 1 or 2 where the kind of ground is.
# kazuma: he has ten times 16 colours. Behind the objects come the pictures of what he throws and of NYORAI.
# edges: the first and the last row of tiles that the original shows. The PS1's screen has 8 lines more at the
# top and at the bottom, and there these rows are shown again, upside down.
# drop: a layer, and a block of its map that belongs to other tiles.
# picture: instead of its tiles the stage has one picture, which the program draws line by line: the layer,
# the first tile, how many tiles. The left 16 go to the first page, the others to the second one.
STAGE_INFO = {
    "1_1": dict(whole=True, bank=0x060A94E8, anims=0x060D1C88, num_anims=6,
                colours=[12, 13, 14, 15, 16, 29, 30, 31, 45, 46, 47],
                drift=[(48, 0x4000, 24), (48, 0x2000, 24), (16, 0x1000, 24), (160, 0, 24)],
                lock=0x20C0, run=0x3360, goal=(0x33D8, 0x01A0, 0x3400, 0x01E0)),
    "1_2": dict(bank=0x060A9946, anims=0x060D1E14, num_anims=9, colours=["L0"],
                drift=[(512, 0, 76)], drift_layer=1, koryu=6,
                lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "7_1": dict(bank=0x060AC138, anims=0x060D2B1C, num_anims=15, colours=["L0", "L2"], flicker=0x060DBBF8,
                drift=[(56, 0, 8), (48, 0x1000, 16), (192, 0, 64)],
                lock=0x7FFF, run=0x2742, goal=(0x2795, 0, 0x27E5, 0x0200)),
    "7_2": dict(bank=0x060AC338, anims=0x060D2B74, num_anims=4, colours=[32, 33, 34, 35, 36, 37],
                drift=[(80, 0, 0), (32, 0x2000, 0), (144, 0, 0)], drift_layer=1,
                boss=24, boss_colours=(0x060E89D4, 0x060E8BD4, 0x060E8DD4),
                lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "2_1": dict(bank=0x060A9B9A, anims=0x060D1F9C, num_anims=13, colours=["L0"], go_signs=True,
                ram="E33", ram_anims=(9, 10, 11),
                drift=[], lock=0x7FFF, run=0x7FFF, goal=(0x0392, 0x01CF, 0x03C2, 0x01E7)),
    "2_2": dict(whole=True, bank=0x060A9F22, anims=0x060D2050, num_anims=14, colours=["L1", "L2"], own_colours=21, ground=1,
                drift=[], lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "3_1": dict(bank=0x060AA226, anims=0x060D24F0, num_anims=19, colours=["L0", "L1", "L2"], go_signs=True,
                lights=(("L1", 256), (0x060DB178, 192, 0x060D2208, 64), (0x060DB378, 192, 0x060D2408, 64),
                        ("L2", 256), (0x060DB778, 256), (0x060DB578, 256)),
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x13E0, 0, 0x13F0, 0x0100)),
    "3_2": dict(bank=0x060AA5A8, anims=0x060D263C, num_anims=9, colours=["L0"], ground=1, more_steps=(7, 8),
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "4_1": dict(bank=0x060AA7B4, anims=0x060D2744, num_anims=19, colours=["L2"],
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x13B0, 0x0380, 0x13EF, 0x0400)),
    "4_2": dict(bank=0x060AAA44, anims=0x060D2858, num_anims=11, colours=[0x060DB978, 0x060DB978, 0x060DB998, 0x060DB9B8, 0x060DB9D8], dancer=32, picture=(1, 0, 18, 20, 14),
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "5_1": dict(bank=0x060AACEA, anims=0x060D2934, num_anims=6, colours=["L0", "L2", 15, 31],
                behind=(1,), rails=((1, 0x156), (0x75, 0xD3, 0xF3, 0x132, 0x133, 0x152, 0x153)),
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7730, goal=(0x77A0, 0, 0x7800, 0x0400)),
    "5_2": dict(bank=0x060AB274, anims=0x060D2984, num_anims=3, colours=["L0"],
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x0262, 0x00B0, 0x0650, 0x00C4)),
    "6_1": dict(bank=0x060ABDD8, anims=0x060D29E8, num_anims=8, colours=["L0", "L1", "L2", 43], ground=1, leaves=2,
                go_signs=(5, 6, 8), muzzle=True,
                drift=[], drift_layer=3, lock=0x7FFF, run=0x2388, goal=(0x23B8, 0x0440, 0x2400, 0x0570)),
    "6_2": dict(bank=0x060AC04A, anims=0x060D2A48, num_anims=3, colours=["L0"], other_tiles=(0x1E7, 25), enemy_steps=(9, 26, 6), nudge=(9, 235, 3),
                drift=[(16, 0x8000, 0), (32, 0xFFFF, 0), (32, 0x8000, 0), (28, 0x4000, 0)], drift_layer=1,
                lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "8_1": dict(bank=0x060AC4F2, anims=0x060D2BCC, num_anims=5, colours=["L0"], go_signs=True,
                drift=[(32, 0x8000, 64), (112, 0x4000, 64), (32, 0x2000, 64), (160, 0, 32)], drift_layer=1,
                lock=0x7FFF, run=0x2770, goal=(0x27D0, 0, 0x2900, 0x0200)),
    "8_2": dict(bank=0x060AC634, anims=0x060D2C64, num_anims=6, colours=["L0"], ground=2,
                lights=((0x060DEF68, 240, 0x060DEF68, 16),),       # the robot's ten, and those of what he shoots
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
    "9_1": dict(bank=0x060AC7D4, anims=0x060D2C90, num_anims=3, colours=["L0"], go_signs=True, whole_row=25,
                # the capsules: dark and glowing. Then the wall in the back, and how its light runs in 16 steps
                lights=((0x060E7198, 256), (0x060E7398, 256), ("L1", 256)) + tuple((0x060E7598 + 512 * i, 256) for i in range(8)),
                drift=[(512, 0, 96)], drift_layer=1, lock=0x7FFF, run=0x7FFF, goal=(0x2FC0, 0, 0x3000, 0x00C0)),
    "9_2": dict(bank=0x060AC812, anims=0x060D2F8C, num_anims=12, kazuma=31, edges=(18, 31), drop=(2, 3),
                # the six spirits, then the bird's feathers, the dragon, NYORAI and the light in his hand
                colours=[0x060D2E9C, 0x060D2EFC, 0x060D2EBC, 0x060D2F1C, 0x060D2EDC, 0x060D2F3C,
                         "L2", (0, 254), (128, 254), (240, 254), (0, 255)],
                # layer 0 as it is and when it glows. Then Kazuma, as usual and with each power, and his arcs
                lights=(("L0", 256), (0x060DBDF8, 256), (0x060E1264, 64, 0x060E1424, 64, 0x060E1264, 128)),
                drift=[], drift_layer=3, lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0)),
}

# ---- stage 9-2: what Kazuma throws, and the magic at the end --------------------
# file, table of its pictures, frames, animations, how many animations
KAZUMA_MORE = (("BIRD.PBC", 0x060E1204, 0x060BC256, 0x060E1C0C, 3),
               ("DRAGON.PBC", 0x060E1230, 0x060BC2A6, 0x060E1C38, 4),
               ("NYORAI.PBC", 0x060D8318, 0x060AE47E, 0x060D8640, 0))
DRAGON_COLOURS, NYORAI_COLOURS, NYORAI_LIGHT, SKY_COLOURS = 0x060E1324, 0x060D836C, 0x060D846C, 0x060D2C9C
LATE_PAGES = 3                                   # the magic's pictures go where the tiles are, and those come back

def kazuma_more(conv, first):
    """pictures, frames, hit areas, animations. The pictures get numbers from first on. Those of NYORAI are
    from late on: they are in another file"""
    pics, frames, boxes, anims, late = {}, [], [], [], 0
    for name, table, bank, steps, count in KAZUMA_MORE:
        with open(os.path.join(conv, "raw", name), "rb") as f:
            raw = f.read()
        at, f0, n = first + len(pics), len(frames), cs.u(table)
        if name.startswith("NYORAI"): late = at
        for i in range(n):
            a, _, mode, w, h = struct.unpack_from(">HHHBB", sh2.P, table - 0x06040000 + 4 + 8 * i)
            w *= 8
            d = np.frombuffer(raw, np.uint8, w * h * cs.bpp(mode) // 8, a * 32)
            if cs.bpp(mode) == 4:
                d = np.stack([d >> 4, d & 15], 1).ravel()
            pics[at + i] = (d.reshape(h, w), cs.bpp(mode))
        got = cs.read_frames(bank)
        frames += [[[p[0] + at] + list(p[1:]) for p in f] for f in got]
        boxes += cs.read_boxes(bank, len(got))
        for a in cs.read_anims(steps, len(got))[:count]:
            anims.append([[s[0] + f0] + s[1:] if isinstance(s[0], int) else s for s in a])
    return pics, frames, boxes, anims, late

def late_file(conv, out, name, m, pics):
    """The magic: its sky, 448 x 224, is on two pages, NYORAI on the third one. Returns where his pictures are"""
    with open(os.path.join(conv, "raw", "NYORAIBG.CHR"), "rb") as f:
        chars = f.read()
    off, = struct.unpack_from(">I", m, 0x1208)
    words = struct.unpack_from(">1024H", m, 0x1220 + off + 3 * 0x800)
    vram = np.zeros((256, 256 * 3), np.uint8)
    for y in range(14):
        for x in range(28):
            v = words[(y + 18) * 32 + x]
            g = np.frombuffer(chars, np.uint8, 256, (v & 0xFFE) * 128).reshape(2, 2, 8, 8).swapaxes(1, 2).reshape(16, 16)
            if v & 0x8000: g = g[:, ::-1]
            if v & 0x4000: g = g[::-1]
            vram[y * 16:y * 16 + 16, x * 16:x * 16 + 16] = g
    where, x, y = {}, 208, 0
    for i, (c, (im, bits)) in enumerate(sorted(pics.items())):
        h, w = im.shape
        px, py = ((0, 0), (128, 0))[i] if i < 2 else (x, y)
        if i >= 2: y += h
        if bits == 4: im = im[:, ::2] | im[:, 1::2] << 4
        vram[py:py + h, 512 + px:512 + px + im.shape[1]] = im
        ox, oy = page_xy(2)                      # a page with 4 bits is only half as wide
        where[c] = (tpage(ox + 64, oy, 4), (px - 128) * 2, py, w, h, 0, 0, w, h, 0, 0) if bits == 4 else (tpage(ox, oy, 8), px, py, w, h, 0, 0, w, h, 0, 0)
    sector, table, data = 1, b"", b""
    for p in range(3):
        x, y = page_xy(p)
        table += struct.pack("<4HI", x, y, 128, 256, sector + len(data) // SECTOR)
        data += vram[:, p * 256:p * 256 + 256].tobytes()
    with open(os.path.join(out, "ST%sN.STG" % name.replace("_", "")), "wb") as f:
        f.write(pad(struct.pack("<4sHHII", b"STG1", 3, 0, 0, 0) + table, SECTOR) + data)
    return where
NO_INFO = dict(bank=0, anims=0, num_anims=0, colours=[], drift=[], lock=0x7FFF, run=0x7FFF, goal=(0x7FFF, 0, 0x7FFF, 0))

def effects(ntex, tex, colours, second, add_clut, go_signs=False, muzzle=False):
    """hit, clank, burst, wall, smoke, the hero's shuriken, the enemies' shuriken, explosion,
    three GO signs (or nothing), the hero's burning shuriken, dust: the order of FX_ and STAR_ in GAME.H"""
    def anim(table, i, first):
        a = cs.read_anims(table + 4 * i, 0xFFF)[0]
        return [[s[0] + first if isinstance(s[0], int) else s[0]] + s[1:] for s in a]
    smoke = 1 + max(s[0] for t, i in ((SPARK_ANIMS, 0), (ITEM_ANIMS, 10)) for s in anim(t, i, 0) if isinstance(s[0], int))
    def bank(a, n):
        f = cs.read_frames(a)
        return f[:n] + [[]] * (n - len(f))
    more = go_signs if isinstance(go_signs, tuple) else (5, 6, 7) if go_signs else ()
    sparks = 1 + max(s[0] for i in (1, 2, 3) + more for s in anim(SPARK_ANIMS, i, 0) if isinstance(s[0], int))
    frames = bank(SMOKE, smoke) + bank(SPARKS, sparks)
    boxes = cs.read_boxes(SMOKE, smoke) + cs.read_boxes(SPARKS, sparks)
    anims = [anim(SPARK_ANIMS, 3, smoke), anim(SPARK_ANIMS, 2, smoke), anim(SPARK_ANIMS, 0, 0), anim(SPARK_ANIMS, 1, smoke), anim(SPARK_ANIMS, 0, 0),
             anim(STAR_ANIMS, 0, smoke), anim(STAR_ANIMS, 1, smoke),
             anim(ITEM_ANIMS, 10, 0)] + [anim(SPARK_ANIMS, i, smoke) for i in more]
    anims += [anims[0]] * (11 - len(anims)) + [anim(STAR_ANIMS, 2, smoke), anim(SPARK_ANIMS, 0, 0)]      # FX_FIRE_STAR, FX_DUST
    pals = [colours[16 * p:16 * p + 16] for p in (3, 4, 2, 3, 0, 0, 0, 1)]
    pals[4] = second[16:32]
    pals = [add_clut(p) for p in pals]
    pals += [add_clut(colours[16 * 5:16 * 6])] * 3 if more else [pals[0]] * 3
    pals += [pals[5], pals[7]]
    if muzzle:
        anims.append(anim(SPARK_ANIMS, 0, 0))
        pals.append(add_clut(second[32:48]))
    return sprite_file(ntex, tex, frames, anims, pals, boxes)

def enemy_colours(e, k):
    """an enemy's palettes of 16 in this stage, in order. Some are darker at night"""
    got = {}
    for at, vals in cs.run_loader(cs.u(cs.ENEMY_LOADERS + 4 * e), k)[1]:
        for i in range(0, len(vals), 16):
            got[at + i] = vals[i:i + 16]
    return [got[a] for a in sorted(got)][:8]

def used_area(im):
    """what is left without the empty edges: x0, y0, x1, y1"""
    ys, xs = np.where(im.any(1))[0], np.where(im.any(0))[0]
    return (int(xs[0]), int(ys[0]), int(xs[-1]) + 1, int(ys[-1]) + 1) if len(ys) else None

def pieces(im, bits, least, depth=2):
    """Cuts a picture in two where that leaves the most empty space out, and those again.
    Not if a cut saves fewer bytes than least. Returns pictures of the full size"""
    def size(b):
        return ((b[2] - b[0]) * bits // 4 + 3) // 4 * 4 * (b[3] - b[1]) // 2 if b else 0
    b = used_area(im)
    if b and bits == 8 and b[2] - b[0] > 124:      # too wide for the half pages that the packer fills
        c = (b[0] + b[2]) // 2
        one, two = im.copy(), im.copy()
        one[:, c:], two[:, :c] = 0, 0
        return pieces(one, bits, least, depth) + pieces(two, bits, least, depth)
    if not b or not depth or not least:
        return [im]
    best, cut = least, None
    for axis in (0, 1):
        for c in range(b[1 - axis] + 4, b[3 - axis] - 3):
            one, two = im.copy(), im.copy()
            if axis: one[:, c:], two[:, :c] = 0, 0
            else: one[c:], two[:c] = 0, 0
            gain = size(b) - size(used_area(one)) - size(used_area(two))
            if gain > best:
                best, cut = gain, (one, two)
    if not cut:
        return [im]
    return pieces(cut[0], bits, least, depth - 1) + pieces(cut[1], bits, least, depth - 1)

def places(k):
    """the enemies and objects (0x1000 and up) of a stage: kind, x, y, way, item"""
    p, out = cs.u(PLACES + 4 * k), []
    while cs.u(p, 2) != 0xFFFF:
        out.append((cs.u(p, 2), cs.s16(p + 2), cs.s16(p + 4), cs.u(p + 6, 2) >> 8, cs.u(p + 6, 2) & 255))
        p += 8
    return out

def starts(k):
    """x, y, and the area that makes this the place to start again: x0, y0, x1, y1"""
    s = lambda a: min(cs.u(a, 2), 0x7FFF)
    out = []
    for i in range(4):
        area = [s(START_AREAS + 24 * k + 8 * (i - 1) + 2 * j) for j in range(4)] if i else [0] * 4
        out.append([s(STARTS + 16 * k + 4 * i), s(STARTS + 16 * k + 4 * i + 2)] + area)
    return out

def all_phases(conv, name):
    """a boss with two or three sets of pictures as one set. Every frame only uses one of them"""
    info, pics = load_set(conv, name)
    if not name.endswith("_P1") or not os.path.isdir(os.path.join(conv, "sprites", name[:-1] + "2")):
        return info, pics
    sets = [pics]
    while os.path.isdir(os.path.join(conv, "sprites", name[:-1] + str(len(sets) + 1))):
        sets.append(load_set(conv, name[:-1] + str(len(sets) + 1))[1])
    first = [sum(max(s) + 1 for s in sets[:i]) for i in range(len(sets))]
    pics = {}
    e, bank = int(name[1:3]), cs.read_frames(cs.u(cs.ENEMY_ANIMS + 8 * int(name[1:3])))
    frames = []
    for i, f in enumerate(bank):
        n = cs.phase_of(e, i, f, bank)
        frames.append([[p[0] + first[n]] + list(p[1:]) for p in f])
        for p in f:
            pics[p[0] + first[n]] = sets[n][p[0]]
    info["frames"] = frames
    return info, pics

# ---- stages -------------------------------------------------------------------

def font_picture():
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("L", (128, 48))
    d = ImageDraw.Draw(im)
    f = ImageFont.load_default_imagefont() if hasattr(ImageFont, "load_default_imagefont") else ImageFont.load_default()
    for i in range(96):
        cell = Image.new("L", (6, 11))
        ImageDraw.Draw(cell).text((0, 0), chr(32 + i), font=f, fill=255)
        im.paste(cell.crop((0, 2, 6, 10)), (i % 16 * 8, i // 16 * 8))
    return (np.array(im) > 100).astype(np.uint8)

# The status display at the top of the screen: 8 x 8 tiles at the end of every stage's .CHR, and
# the tables that say which ones make a digit or a piece of a bar.
HUD_TILES, HUD_COLOURS = 0x58000, 0x060CEBB4     # 4 palettes, 34 bytes apart
HUD_DIGITS, HUD_BARS, HUD_BOSS = 0x060ACBD8, 0x060D3064, 0x060ACB30

def hud_picture(chars):
    """144 x 64, the places are the HUD_ names in STATUS.C"""
    d = np.frombuffer(chars, np.uint8, 0xA0 * 32, HUD_TILES)
    tiles = np.stack([d >> 4, d & 15], 1).reshape(-1, 8, 8)
    im = np.zeros((64, 144), np.uint8)
    def put(x, y, *rows):
        for j, r in enumerate(rows):
            for i, t in enumerate(r):
                im[y + j * 8:y + j * 8 + 8, x + i * 8:x + i * 8 + 8] = tiles[t & 0x3FF]
    two = lambda a: ([cs.u(a, 2)], [cs.u(a + 2, 2)])
    for i in range(10):
        put(i * 8, 0, *two(HUD_DIGITS + 4 * i))
    put(80, 0, [0], [0x1B])                                          # the line between a picture and its number
    put(88, 0, [0x80, 0x81], [0x82, 0x83])                           # shuriken
    put(104, 0, [0x8A, 0x8B], [0x8C, 0x8D])                          # life
    put(120, 0, [0x8E, 0x84, 0x85], [0x8F, 0x86, 0x87], [0x90, 0x88, 0x89])      # spirit
    put(0, 16, range(0x60, 0x66), range(0x70, 0x76))                 # PLAYER
    put(48, 16, *[[cs.u(HUD_BOSS + 10 * r + 2 * i, 2) for i in range(5)] for r in (0, 1)])
    for c in range(4):                                               # 8 lengths of each colour
        for i in range(8):
            put(8 + (c % 2 * 8 + i) * 8, 32 + c // 2 * 16, *two(cs.u(HUD_BARS + 4 * c) + 4 * i + 4))
    put(0, 32, *two(cs.u(HUD_BARS)))                                 # empty
    put(136, 32, [0x25], [0x35])                                     # the right end
    return im

# The pause screen: a table of five pictures (the first two are empty, the program there writes the
# numbers into them), then the pictures, packed, 32 colours, and ten digits of 12 x 16.
PAUSE_TABLE, PAUSE_PICTURES, PAUSE_COLOURS, PAUSE_DIGITS = 0x060D8690, 0x060D86BC, 0x060D929C, 0x060D92DC

def pause_pictures():
    """PAUSE; SCORE and HIGH; the digits: the order of pause[] in the STAGE"""
    raw, at, pics = unpack(sh2.P[PAUSE_PICTURES - 0x06040000:])[0], 0, []
    nibbles = lambda b, w: np.stack([np.frombuffer(b, np.uint8) >> 4, np.frombuffer(b, np.uint8) & 15], 1).reshape(-1, w)
    for i in range(cs.u(PAUSE_TABLE)):
        w, h = cs.u(PAUSE_TABLE + 10 + 8 * i, 2) >> 8, cs.u(PAUSE_TABLE + 10 + 8 * i, 2) & 255
        pics.append(nibbles(raw[at:at + w * 4 * h], w * 8))
        at += cs.u(PAUSE_TABLE + 6 + 8 * i, 2) * 32
    d = PAUSE_DIGITS - 0x06040000
    digits = nibbles(sh2.P[d:d + 960], 12).reshape(10, 16, 12)
    return pics[2], np.concatenate([pics[3], pics[4]], 1), np.concatenate(list(digits), 1)

def stage(conv, out, name, hero_pal, least=0):
    """least: see pieces(). 0 = keep every picture whole. Returns False if it did not fit"""
    k = STAGES.index(name)
    raw = lambda n: open(os.path.join(conv, "raw", n), "rb").read()
    m, chars = raw("STAGE%s.MAP" % name), raw("STAGE%s.CHR" % name)
    with open(os.path.join(conv, "stages", "stages.json")) as f:
        info = json.load(f)["STAGE" + name]
    offs = struct.unpack_from(">3I", m, 0x1200)
    masks = [cs.u(0x060A8BCC + 2 * i, 2) for i in range(16)]

    # every different tile once. Tiles that the map flips must not touch the left or
    # top edge of a page, because a flipped polygon starts one pixel outside it
    entries, pics, flips = {}, {}, {}
    more = STAGE_INFO.get(name, NO_INFO)
    ground = more.get("ground", 0)
    def tile(v, i, solid=None):
        a = ((v & 0xFFE) << 2 | i << 12) * 32
        d = chars[a:a + 256]
        attr = (v & 0xFFF) >> 1
        attr = struct.unpack_from(">H", m, i * 0x400 + attr * 2)[0] if attr < 0x200 else 0
        if solid is None: solid = masks[attr & 15] | (attr >> 4 & 7) << 4 if i in (ground, more.get("leaves")) and attr & 15 else 0
        if i == ground and not solid:
            solid = next((n + 1 << 4 for n, nums in enumerate(more.get("rails", ())) if (v & 0xFFF) >> 1 & 0x1FF in nums), 0)
        if len(d) < 256: d = bytes(256)
        if not any(d) and not solid:
            return 0
        if any(d):
            g = np.frombuffer(d, np.uint8).reshape(2, 2, 8, 8).swapaxes(1, 2).reshape(16, 16)
            pics.setdefault(d, g)
            flips[d] = flips.get(d, 0) | v >> 14
        e = entries.setdefault((d, solid), len(entries) + 1)
        return e | (0 if i in more.get("behind", ()) else v >> 13 & 1) << 12 | (v & 0x4000) | (v & 0x8000)
    layers = []
    if more.get("drop"):
        info["layers"][more["drop"][0]]["cells"] = [255 if c == more["drop"][1] else c for c in info["layers"][more["drop"][0]]["cells"]]
    for i, L in enumerate(info["layers"]):
        nblocks = max([c for c in L["cells"] if c != 255], default=-1) + 1
        words = struct.unpack_from(">%dH" % (nblocks * 1024), m, 0x1220 + offs[i])
        cells = [tile(v, i) for v in words]
        if more.get("edges") and i < 2:          # nothing of these copies is solid
            top, bottom = more["edges"]
            for x in range(32):
                for to, src in ((top - 1, top), ((bottom + 1) % 32, bottom)):
                    cells[to * 32 + x] = tile(words[src * 32 + x] ^ 0x4000, i, 0)
        layers.append((L, cells))
    crate = [tile(v, 0) for v in CRATE] if more["bank"] else [0] * 4
    first, count = more.get("other_tiles", (0, 0))
    others = [tile((first + i) * 2, 0) for i in range(count)]
    if len(entries) > 4094:
        sys.exit("too many different tiles")
    spots = [(p, x, y) for p in range(10) for y in range(16) for x in range(16)]
    inner = [d for d in pics if flips[d]]
    outer = [d for d in pics if not flips[d]]
    picture = more.get("picture")
    if picture:
        pics = {}
    npages = 2 if picture else -(-len(pics) // 256)
    place = {}
    for s in spots[:len(pics)]:
        edge = s[1] == 0 or s[2] == 0
        src = outer if (edge or not inner) else inner
        if not src:
            sys.exit("too many flipped tiles for the page edges")
        place[src.pop()] = s
    vram = np.zeros((512, 2048), np.uint8)       # in bytes
    for d, (p, x, y) in place.items():
        px, py = page_xy(p)
        vram[py + y * 16:py + y * 16 + 16, px * 2 + x * 16:px * 2 + x * 16 + 16] = pics[d]
    if picture:
        l, tx, ty, wide, high = picture
        L = info["layers"][l]
        for y in range(high):
            for x in range(wide):
                b = L["cells"][(ty + y >> 5) * L["blocks_w"] + (tx + x >> 5)]
                v, = struct.unpack_from(">H", m, 0x1220 + offs[l] + b * 0x800 + (ty + y & 31) * 64 + (tx + x & 31) * 2)
                a = ((v & 0xFFE) << 2 | l << 12) * 32
                g = np.frombuffer(chars, np.uint8, 256, a).reshape(2, 2, 8, 8).swapaxes(1, 2).reshape(16, 16)
                if v & 0x8000: g = g[:, ::-1]
                if v & 0x4000: g = g[::-1]
                px, py = page_xy(x // 16)
                vram[py + y * 16:py + y * 16 + 16, px * 2 + x % 16 * 16:px * 2 + x % 16 * 16 + 16] = g
    tiles = bytearray(struct.pack("<BBBB", 0, 0, 255, 0))
    for (d, solid) in entries:                   # u, v, page (255 = nothing to draw), solid quarters + 16 * kind of ground
        p, x, y = place.get(d, (255, 0, 0))
        tiles += struct.pack("<BBBB", x * 16, y * 16, p, solid)

    # colour tables
    colours = np.zeros((16, 256), "<u2")
    pal = struct.unpack(">768H", m[0xC00:0x1200])
    for i in range(3):
        colours[i] = [ps1_colour(v, c == 0) for c, v in enumerate(pal[i * 256:i * 256 + 256])]
    colours[3] = [ps1_colour(v, c == 0) for c, v in enumerate(hero_pal)]
    nclut = 0
    def add_clut(vals):
        nonlocal nclut
        x, y = nclut % 16 * 16, 4 + nclut // 16
        colours[y][x:x + 16] = [ps1_colour(v, c == 0) for c, v in enumerate(vals)]
        nclut += 1
        if y > 9:
            sys.exit("too many colour tables")   # the rows from 250 are for the magic, see MAGIC.C
        return clut_id(x, 240 + y)
    font_clut = add_clut([0, 0x7FFF] + [0] * 14)
    flicker = clut_id(0, 242)
    if more.get("flicker"):
        flicker = clut_id(0, 255)
        colours[15] = [ps1_colour(cs.u(more["flicker"] + 2 * c, 2), c == 0) for c in range(256)]

    # sprites that belong to this stage
    have = sorted(os.path.basename(p) for p in glob.glob(os.path.join(conv, "sprites", "*")))
    names, sets_of = [], [255] * 40                # sets_of: enemy number -> which set
    for s in range(5):
        e = cs.u(cs.ENEMY_SLOTS + 10 * k + 2 * s, 2)
        found = [n for n in have if n.startswith("E%02d_" % e)][:1]
        if found: sets_of[e] = len(names)
        names += found
    names += ["OBJ_" + name, "COMMON"]
    late = {}
    sets, rects, art, same = [], [(128, 48, ("FONT", 0)), (144, 64, ("HUD", 0))], {("FONT", 0): font_picture(), ("HUD", 0): hud_picture(chars)}, {}
    for i, im in enumerate(pause_pictures()):
        art["PAUSE", i] = im
        rects.append(((im.shape[1] + 3) // 4 * 4, im.shape[0], ("PAUSE", i)))
    for n in names:
        inf, pcs = all_phases(conv, n)
        if more.get("nudge") and n.startswith("E%02d" % more["nudge"][0]):
            inf["frames"][more["nudge"][1]][more["nudge"][2]][2] += 1
        if more.get("kazuma") and n[:3] == "OBJ":
            pcs2, frames2, boxes2, anims2, first_late = kazuma_more(conv, max(pcs) + 1)
            late = late_file(conv, out, name, m, {c: p for c, p in pcs2.items() if c >= first_late})
            pcs.update({c: p for c, p in pcs2.items() if c < first_late})
            own_frames = len(inf["frames"])
            inf["frames"] = inf["frames"] + frames2
        stays = None                             # which pictures go to video memory, None = all
        if n[:3] == more.get("ram"):
            seen = {f[0] for a in more["ram_anims"] for f in inf["animations"][a] if isinstance(f[0], int)}
            stays = {p[0] for f in seen for p in inf["frames"][f]}
        elif n != "COMMON" and not (n[:3] == "OBJ" and more.get("whole")):              # each piece is one more picture, and one more part of its frames
            more_of, nr = {}, max(list(pcs) + (list(late) if n[:3] == "OBJ" else [])) + 1
            for c, (im, bits) in list(pcs.items()):
                p = pieces(im, bits, least)
                pcs[c] = (p[0], bits)
                more_of[c] = [c] + list(range(nr, nr + len(p) - 1))
                for q in p[1:]:
                    pcs[nr] = (q, bits)
                    nr += 1
            inf["frames"] = [[[q] + part[1:] for part in f for q in more_of.get(part[0], [part[0]])] for f in inf["frames"]]
        trims = {}
        for c, (im, bits) in pcs.items():
            b = used_area(im)
            if not b:
                trims[c] = None
                continue
            x, y = b[:2]
            cut = im[y:b[3], x:b[2]]
            if stays is not None and c not in stays:
                trims[c] = (cut, x, y, cut.shape[1], cut.shape[0], im.shape[1], im.shape[0], bits)
                continue
            key = (cut.shape, cut.tobytes(), bits)
            if key not in same:
                same[key] = (n, c)
                art[n, c] = cut if bits == 4 else np.stack([cut & 15, cut >> 4], 2).reshape(len(cut), -1)
                rects.append(((art[n, c].shape[1] + 3) // 4 * 4, cut.shape[0], (n, c)))
            trims[c] = (same[key], x, y, cut.shape[1], cut.shape[0], im.shape[1], im.shape[0], bits)
        sets.append((n, inf, trims))
    used_rows = 256 if picture else -(-(len(pics) - 256 * (npages - 1)) // 16) * 16
    bins, where = [], {}
    def add_bin(x, y, v, h):
        bins.append((len(where), 256, h))
        where[len(where)] = (x, y, v)
    for p in range(npages, 10):
        x, y = page_xy(p)
        add_bin(x, y, 0, 256), add_bin(x + 64, y, 0, 256)
    add_bin(960, 256, 0, 256)
    if picture:                                  # its second page has half a page left, and below it there are some lines
        add_bin(page_xy(1)[0] + 64, page_xy(1)[1], 0, 256)
        for p, dx in ((0, 0), (0, 64), (1, 0)):
            add_bin(page_xy(p)[0] + dx, page_xy(p)[1], picture[4] * 16, 256 - picture[4] * 16)
    # this half page is for the pictures that come from main memory: the magic, and some bosses
    gone = next(i for i in where if where[i][:2] == RAM_PLACE)
    bins = [b for b in bins if b[0] != gone]
    if used_rows < 256:                          # the unused end of the last tile page
        x, y = page_xy(npages - 1)
        add_bin(x, y, used_rows, 256 - used_rows), add_bin(x + 64, y, used_rows, 256 - used_rows)
    done, left = pack(rects, bins, 4)
    area = sum(w * h for w, h, _ in rects) // 2048
    room = sum(h * 128 for _, _, h in bins) // 1024
    print("stage %s: %d tiles in %d pages; sprites %d KB in %d KB of space%s" % (
        name, len(pics), npages, area, room, "" if not left else "; %d did not fit" % len(left)))
    if left:
        return False
    for i, (b, u0, v0) in done.items():
        a = art[i]
        x, y, v = where[b]
        h, w = a.shape
        wide = np.zeros((h, (w + 3) // 4 * 4), np.uint8)
        wide[:, :w] = a
        vram[y + v + v0:y + v + v0 + h, x * 2 + u0 // 2:x * 2 + u0 // 2 + wide.shape[1] // 2] = wide[:, ::2] | wide[:, 1::2] << 4

    blobs = []
    for n, inf, trims in sets:
        tex, pixels, at_pixel = {}, b"", {}
        for c, t in trims.items():
            if t is not None and isinstance(t[0], np.ndarray):
                g = t[0]
                if t[7] == 4:
                    g = np.pad(g, ((0, 0), (0, g.shape[1] & 1)))
                    g = g[:, ::2] | g[:, 1::2] << 4
                g = np.pad(g, ((0, 0), (0, -g.shape[1] % 4))).astype(np.uint8)
                at_pixel[c] = len(pixels)
                tex[c] = (tpage(*RAM_PLACE, t[7]), 0, 0, t[3], t[4], t[1], t[2], t[5], t[6], g.shape[1], 0)
                pixels += g.tobytes()
                continue
            if t is None or t[0] not in done:
                continue
            b, u0, v0 = done[t[0]]
            x, y, v = where[b]
            # one is 256 wide. That number is only needed for turning a picture around, and it never does
            tex[c] = (tpage(x, y, t[7]), u0 if t[7] == 4 else u0 // 2, v + v0, t[3], t[4], t[1], t[2], min(t[5], 255), t[6], 0, 0)
        if n.startswith("OBJ") and more["bank"]:
            pals = [clut_id(0, 240 + int(c[1])) if isinstance(c, str) else c if isinstance(c, tuple) else [cs.u(c + 2 * i, 2) for i in range(16)] if c > 47 else list(pal[c * 16:c * 16 + 16]) for c in more["colours"]]
            pals = [clut_id(p[0], p[1]) if isinstance(p, tuple) else p for p in pals]
        elif n.startswith("OBJ"):
            pals = [pal[cs.OBJECTS[name][2] * 16:][:16]] if cs.OBJECTS[name][2] else [pal[:16]]
        elif n == "COMMON":
            pals = [inf["palettes"][0]["bgr555"][16 * c:16 * c + 16] for c in (9, 10, 7, 8, 6, 11, 12, 13, 14)]
        elif n[:3] == more.get("ram"):           # a row of their own: 128 colours, and 16 for the 4-bit pictures
            own = inf["palettes"]
            colours[15][:128] = [ps1_colour(v, c == 0) for c, v in enumerate(own[0]["bgr555"])]
            colours[15][128:144] = [ps1_colour(v, c == 0) for c, v in enumerate(own[1]["bgr555"])]
            pals = [clut_id(0, 255), clut_id(128, 255)]
        elif more.get("own_colours") == int(n[1:3]):   # the smoke has the other ones, and the arcs only the last 16
            got = {}
            for s in range(1, 4):
                for q in load_set(conv, n[:-1] + str(s))[0]["palettes"]:
                    got.setdefault((q["first_colour"], len(q["bgr555"])), q["bgr555"])
            print("   palettes:", sorted(got))
            big, small = [got[a] for a in sorted(got)][:2]
            colours[14][:] = [ps1_colour(v, c in (0, 240)) for c, v in enumerate(big)]
            colours[15][:128] = [ps1_colour(v, c == 0) for c, v in enumerate(small)]
            pals = [clut_id(0, 254), clut_id(240, 254), clut_id(0, 255)]
        elif more.get("dancer") == int(n[1:3]):    # her shadow has two more, which the program makes red
            got = {q["first_colour"]: q["bgr555"] for q in inf["palettes"]}
            colours[14][:] = [ps1_colour(v, c == 0) for c, v in enumerate(got[0x500])]
            for i, q in enumerate([got[0x500][0xD0:0xE0], got[0x500][0xE0:0xF0], got[0x500][0xF0:], got[0x600], got[0x610], got[0x620]]):
                colours[15][16 * i:16 * i + 16] = [ps1_colour(v, c == 0) for c, v in enumerate(q)]
            pals = [clut_id(0, 254)] + [clut_id(16 * i, 255) for i in range(6)]
        elif more.get("kazuma") == int(n[1:3]):    # 16 for him, his arcs, the explosions, the six spirits, one more
            pals = [q["bgr555"] for q in sorted(inf["palettes"], key=lambda q: q["first_colour"])]
            for i in range(128):
                colours[14][i] = ps1_colour(cs.u(DRAGON_COLOURS + 2 * i, 2), i == 0)
                colours[14][128 + i] = ps1_colour(cs.u(NYORAI_COLOURS + 2 * i, 2), i in (0, 112))
            for i in range(256):
                colours[15][i] = ps1_colour(cs.u(SKY_COLOURS + 2 * i, 2), i == 0)
        elif more.get("whole_row") == int(n[1:3]):
            colours[14][:] = [ps1_colour(v, c == 0) for c, v in enumerate(inf["palettes"][0]["bgr555"])]
            pals = [clut_id(0, 254)]
        elif more.get("koryu") == int(n[1:3]):     # his 256, those of the fire, and room for the blood
            own = inf["palettes"]
            colours[14][:] = [ps1_colour(v, c == 0) for c, v in enumerate(own[0]["bgr555"])]
            colours[15][:16] = [ps1_colour(v, c == 0) for c, v in enumerate(own[1]["bgr555"])]
            pals = [clut_id(0, 254), clut_id(0, 255), clut_id(16, 255)]
        elif more.get("boss") == int(n[1:3]):      # the 4-bit pictures use the last 16s of his 256 colours
            pals = [clut_id(0, 255), clut_id(224, 255), clut_id(240, 255)]
        else:
            pals = enemy_colours(int(n[1:3]), k)
            if any(t and t[7] == 8 for t in trims.values()):     # all 128 again in one row, for the 8-bit pictures
                own = sum(pals, [])
                colours[14][:len(own)] = [ps1_colour(v, c == 0) for c, v in enumerate(own)]
                pals = pals + [clut_id(0, 254)]
        cl = [p if isinstance(p, int) else add_clut(p) for p in pals]
        boxes = ()
        if n[0] == "E":
            boxes = cs.read_boxes(cs.u(cs.ENEMY_ANIMS + 8 * int(n[1:3])), len(inf["frames"]))
        anims = inf["animations"]
        if n[0] == "E" and int(n[1:3]) == more.get("enemy_steps", (0,))[0]:
            _, a, count = more["enemy_steps"]
            at_step = cs.u(cs.u(cs.ENEMY_ANIMS + 8 * int(n[1:3]) + 4) + 4 * a) + 4 * len(anims[a])
            for i in range(count):
                op, val = cs.u(at_step + 4 * i, 2), cs.u(at_step + 4 * i + 2, 2)
                anims[a] = anims[a] + [["end", 0] if op == 0xFF00 else [op & 0xFFF, val]]
        if n.startswith("OBJ") and more["bank"]:
            boxes = cs.read_boxes(more["bank"], own_frames if late else len(inf["frames"]))
            anims = cs.read_anims(more["anims"], own_frames if late else len(inf["frames"]))[:more["num_anims"]]
            if late:
                boxes += boxes2
                anims += [[[s[0] + own_frames] + s[1:] if isinstance(s[0], int) else s for s in a] for a in anims2]
                tex.update(late)
            for a in more.get("more_steps", ()):
                at_step = cs.u(more["anims"] + 4 * a) + 4 * len(anims[a])
                while True:
                    op, val = cs.u(at_step, 2), cs.u(at_step + 2, 2)
                    at_step += 4
                    if op >= 0xF000:
                        anims[a] = anims[a] + [["goto", val]]
                        break
                    anims[a] = anims[a] + [[op & 0xFFF, val]]
        size = len(sprite_file(max(tex) + 1, tex, inf["frames"], anims, cl, boxes))
        for c, a in at_pixel.items():
            tex[c] = tex[c][:10] + (size + a,)
        blobs.append((n, sprite_file(max(tex) + 1, tex, inf["frames"], anims, cl, boxes) + pixels))
        if n == "COMMON":
            blobs.append(("EFFECTS", effects(max(trims) + 1, tex, inf["palettes"][0]["bgr555"], inf["palettes"][1]["bgr555"], add_clut, more.get("go_signs"), more.get("muzzle"))))

    # the part that stays in main memory
    head = 4 + 3 * 28 + 8 + 4 + 8 * 4 + 8 + 12 + 8 + 4 * 8 + 4 * 12 + 12 + 40 + 8 + 4 + 12 + 16
    body = bytearray()
    def put(b):
        at = head + len(body)
        body.extend(pad(b, 4))
        return at
    tiles_at = put(tiles)
    recs = b""
    for i, (L, cells) in enumerate(layers):
        lay = put(bytes(L["cells"]))
        blk = put(struct.pack("<%dH" % len(cells), *cells))
        px = lambda v: (v - 0x04000000) >> 16
        recs += struct.pack("<HHhhHHHHIII", L["blocks_w"], L["blocks_h"], px(L["origin_x"]), px(L["origin_y"]) - (8 if more.get("edges") and not L["scroll_rate_y"] else 0),
                            L["scroll_rate_x"], L["scroll_rate_y"], L["priority"], clut_id(0, 240 + L["palette"]), lay, blk, 0)
    at = [put(b) for _, b in blobs]
    boss = [[ps1_colour(cs.u(a + 2 * c, 2), c in (0, 224, 240)) for c in range(256)] for a in more.get("boss_colours", ())]
    for row in more.get("lights", ()):
        new = []
        for a, n in zip(row[::2], row[1::2]):
            new += [int(c) for c in colours[int(a[1])]] if isinstance(a, str) else [ps1_colour(cs.u(a + 2 * c, 2), c == 0 and not new) for c in range(n)]
        boss.append(new)
    boss_at = put(struct.pack("<%dH" % (256 * len(boss)), *sum(boss, []))) if boss else 0
    if others:
        boss_at = put(struct.pack("<%dH" % len(others), *others))
    if more.get("boss"):
        colours[15] = boss[1]
    who = places(k)
    places_at = put(b"".join(struct.pack("<HhhBB", *p) for p in who))
    b, hud_u, hud_v = done["HUD", 0]
    x, y, v = where[b]
    hud = (tpage(x, y, 4), hud_u, v + hud_v) + tuple(add_clut([cs.u(HUD_COLOURS + 34 * i + 2 * c, 2) for c in range(16)]) for i in range(4))
    pause = b""
    for i in range(3):
        b, u0, v0 = done["PAUSE", i]
        x, y, v = where[b]
        pause += struct.pack("<HBB", tpage(x, y, 4), u0, v + v0)
    pause += struct.pack("<HH", *(add_clut([cs.u(PAUSE_COLOURS + 32 * i + 2 * c, 2) for c in range(16)]) for i in range(2)))
    b, u0, v0 = done["FONT", 0]
    x, y, v = where[b]
    cam = [(c - 0x04000000) >> 16 for c in info["camera_max"]]
    whole = (struct.pack("<HH", *cam) + recs + struct.pack("<II", tiles_at, len(entries) + 1) +
             struct.pack("<I", len(at)) + struct.pack("<8I", *(at + [0] * 8)[:8]) +
             struct.pack("<HBBHH", tpage(x, y, 4), u0, v + v0, font_clut, ground) +
             struct.pack("<III", places_at, len(who), cs.u(STAR_SPEEDS + 4 * k)) +
             struct.pack("<4H", *crate) + struct.pack("<16H", *sum([list(d) + [0] for d in more["drift"]] + [[0] * 4] * 4, [])[:16]) +
             b"".join(struct.pack("<6h", *s) for s in starts(k)) +
             struct.pack("<6h", more["lock"], more["run"], *more["goal"]) + bytes(sets_of) +
             struct.pack("<HhHH", k, (info["camera_min"][1] - 0x04000000) >> 16, flicker, more.get("drift_layer", 2)) + struct.pack("<I", boss_at) + struct.pack("<HBB4H", *hud) + pause + body)
    pictures = [(0, 240, 256, 16, colours.tobytes())]
    for p in range(10):
        x, y = page_xy(p)
        pictures.append((x, y, 128, 256, vram[y:y + 256, x * 2:x * 2 + 256].tobytes()))
    pictures.append((960, 256, 64, 256, vram[256:512, 1920:2048].tobytes()))
    sector, table, data = 1, b"", b""
    for x, y, w, h, d in pictures:
        table += struct.pack("<4HI", x, y, w, h, sector + len(data) // SECTOR)
        data += pad(d, SECTOR)
    first = struct.pack("<4sHHII", b"STG1", len(pictures), len(at), sector + len(data) // SECTOR, len(whole)) + table
    fn = os.path.join(out, "ST%s.STG" % name.replace("_", ""))
    with open(fn, "wb") as f:
        f.write(pad(first, SECTOR) + data + pad(whole, SECTOR))
    print("   sets: %s; %d KB stays in main memory" % (", ".join("%s %d" % (n, len(b) // 1024) for n, b in blobs), len(whole) // 1024))
    return True

def main():
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    src, conv, out = sys.argv[1:4]
    with open(os.path.join(conv, "raw", "SHINOBI.PPB"), "rb") as f:
        sh2.P = f.read()
    with open(os.path.join(src, "files", "A.BIN"), "rb") as f:
        sh2.A = f.read()
    os.makedirs(out, exist_ok=True)
    pal = hero(src, conv, out)
    magic(conv, out)
    for s in ([sys.argv[4]] if len(sys.argv) == 5 else ["1_1"]):
        for least in (0, 256, 160, 96):              # cuts up the pictures if they do not fit whole
            if stage(conv, out, s, pal, least):
                break
        else:
            sys.exit("not enough video memory")

if __name__ == "__main__":
    main()
