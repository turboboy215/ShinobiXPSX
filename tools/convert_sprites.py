#!/usr/bin/env python3
"""Step 3 of the Shinobi-X PS1 port: decode every sprite set.

usage: python convert_sprites.py <extracted folder> <converted folder>
       (run unpack_assets.py first; needs numpy and pillow)

Writes, under <converted folder>/sprites/<SET>/:
  FRAMES.png    every assembled animation frame, for checking by eye
  TEXTURES.BIN  the raw textures, 4 or 8 bits per pixel, first pixel in the high nibble
  SPRITE.JSON   textures, palettes (Saturn BGR555), frames, animations;
                "first_colour" is the default palette start for each texture

Frame part = [texture, x, y, flip]; x, y are added to the object position, y goes
down, flip bit 0 = horizontal, bit 1 = vertical. Animation step = [frame, ticks] or
[command name, value].
"""
import sys, os, glob, json, struct
import numpy as np
from PIL import Image
import sh2

B = 0x06040000
VRAM = 0x25C04740                                # where a .SPR file is loaded
ENEMY_SLOTS, ENEMY_LOADERS, ENEMY_ANIMS = 0x060A92A0, 0x060A920C, 0x060A93A0
OBJECT_LOADER, HUD_LOADER = 0x060600CC, 0x06040A90
PLAYER_FRAMES, PLAYER_PALETTES = 0x060CB190, 0x060CA7DC
STAGES = "7_1 7_2 2_1 2_2 3_1 3_2 4_1 4_2 5_1 5_2 6_1 6_2 1_1 1_2 8_1 8_2 9_1 9_2".split()

NAMES = {1: "NINJA", 2: "SWORDSMAN", 3: "FIGHTER_A", 4: "STAFF_FIGHTER", 5: "WINGED_GREEN",
         6: "KORYU", 7: "SICKLE_BLUE", 9: "BOSS_6", 10: "CHAIN_BALL", 11: "HAWK", 12: "SNAKE",
         15: "SWORDSMAN_B", 21: "UKYOU", 22: "SOLDIER", 23: "ROBOT", 24: "HANNYA", 25: "MACHINE",
         26: "WINGED_BOSS", 31: "KAZUMA", 32: "BOSS_4", 34: "HEADS", 35: "NINJA_B", 36: "NINJA_C"}

# Later boss phases: enemy id -> (stage, [loader, ...]) and which frames use which phase.
# 0 = the normal loader, 1.. = the extra loaders. Worked out by checking the frames.
PHASES = {6:  (13, [0x0606B3D4, 0x0606B4E0]),
          21: (3,  [0x06071CEC, 0x06071DDC]),
          24: (1,  [0x060A0128]),
          31: (17, [0x0607E810])}

# Stage objects: animation bank, animation table, palettes for 8-bit and 4-bit textures.
# Objects share the background palettes. The choice is by eye, one per stage; the game
# sets it per object, so a few objects may need another one. None = not settled yet.
OBJECTS = {"1_1": (0x060A94E8, 0x00, 0x2D), "1_2": (0x060A9946, 0x00, None), "2_1": (0x060A9B9A, 0x00, None),
           "2_2": (0x060A9F22, 0x10, None), "3_1": (0x060AA226, 0x20, None), "3_2": (0x060AA5A8, 0x00, None),
           "4_1": (0x060AA7B4, 0x20, None), "4_2": (0x060AAA44, 0x00, None), "5_1": (0x060AACEA, 0x00, 0x0F),
           "5_2": (0x060AB274, 0x00, None), "6_1": (0x060ABDD8, 0x20, None), "6_2": (0x060AC04A, 0x00, None),
           "7_1": (0x060AC138, 0x00, None), "7_2": (0x060AC338, 0x00, None), "8_1": (0x060AC4F2, 0x00, None),
           "8_2": (0x060AC634, 0x00, None), "9_1": (0x060AC7D4, 0x00, None), "9_2": (0x060AC812, 0x00, None)}

COMMANDS = {0xF9: "nop", 0xFA: "sound", 0xFB: "hold", 0xFC: "set_flags", 0xFD: "event",
            0xFE: "goto", 0xFF: "end"}

def u(a, n=4):
    return int.from_bytes(sh2.P[a - B:a - B + n], "big")

def s16(a):
    return sh2.sx(u(a, 2), 16)

def cstr(a):
    if not B <= a < B + len(sh2.P):
        return ""
    return sh2.P[a - B:sh2.P.index(b"\0", a - B)].decode("latin1")

def run_loader(fn, stage):
    """Run one of the game's loaders; return the textures, palettes and files it asks for."""
    tex, pal, files = [], [], []
    def on_tex(c):
        tex.append((c.r[4] & 0xFFFF, c.r[5] & 0xFFFF, c.r[6] & 0xFFFF, c.r[7] & 0xFFFF, c.ld(c.r[15], 4)))
    def on_pal(c):
        n, a = c.r[5] & 0xFFFF, c.r[6]
        pal.append((c.r[4] & 0xFFFF, [c.ld(a + 2 * i, 2) for i in range(n)]))
    def on_tint(c):                              # same, with an RGB offset (night stages)
        n, a = c.r[5] & 0xFFFF, c.r[6]
        add = [sh2.sx(v, 16) for v in (c.r[7], c.ld(c.r[15], 4), c.ld(c.r[15] + 4, 4))]
        out = []
        for i in range(n):
            v, w = c.ld(a + 2 * i, 2), 0
            for k in range(3):
                w |= max(0, min(31, ((v >> 5 * k & 31) * 8 + add[k]) >> 3)) << 5 * k
            out.append(w)
        pal.append((c.r[4] & 0xFFFF, out))
    def on_file(c):
        files.append((c.r[4], c.ld(c.r[15], 4), cstr(c.ld(c.r[15] + 4, 4))))
        c.r[0] = 0
    def on_unpack(c):
        c.r[0] = 0
    c = sh2.CPU({0x06006E08: on_tex, 0x06005C30: on_pal, 0x06005C8C: on_tint,
                 0x06004A1C: on_file, 0x060049C4: on_file, 0x06004EE8: on_unpack})
    c.st(0x0602528E, stage, 2)
    c.call(fn)
    return tex, pal, files

def bpp(mode):
    return 4 if mode <= 8 else 8

def cut(vram, off, w, h, mode):
    n = w * h * bpp(mode) // 8
    d = bytes(vram[off:off + n])
    if len(d) != n:
        sys.exit("texture at 0x%X runs past the sprite data" % off)
    if mode in (16, 24):                         # 64- and 128-colour modes
        d = bytes(b & (63 if mode == 16 else 127) for b in d)
    return {"w": w, "h": h, "bpp": bpp(mode), "colours": {16: 64, 24: 128}.get(mode, 1 << bpp(mode)), "data": d}

def pixels(t):
    d = np.frombuffer(t["data"], np.uint8)
    if t["bpp"] == 4:
        d = np.stack([d >> 4, d & 15], 1).ravel()
    return d.reshape(t["h"], t["w"])

def read_frames(a):
    frames = []
    for i in range(u(a, 2) // 2):
        p = a + u(a + 2 * i, 2)
        frames.append([[u(p + 2 + 8 * k, 2), s16(p + 4 + 8 * k), s16(p + 6 + 8 * k), u(p + 8 + 8 * k, 2)]
                       for k in range(u(p, 2))])
    return frames

def read_boxes(a, nframes):
    """hit areas of each frame: kind (0 body, 1 guard, 2 weapon, 3 weak spot), x0, y0, x1, y1"""
    out = []
    for i in range(nframes):
        p = a + u(a + 2 * i, 2)
        p += 2 + 8 * u(p, 2)
        boxes = []
        while u(p, 2) != 0xFFFF and len(boxes) < 11:
            boxes.append([s16(p + 2 * k) for k in range(5)])
            p += 10
        out.append(boxes)
    return out

def read_anims(table, nframes):
    anims = []
    while B <= u(table + 4 * len(anims)) < B + len(sh2.P) and len(anims) < 400:
        p, steps, after = u(table + 4 * len(anims)), [], 0
        while len(steps) < 400:
            op, val = u(p, 2), u(p + 2, 2)
            p += 4
            if op >= 0xF000:
                name = COMMANDS.get(op >> 8, "op_%04X" % op)
                steps.append([name, val])
                if name == "hold": after = val           # the pictures to finish with start at this step
                if name in ("end", "goto") and len(steps) > after:
                    break
            elif op == 0xEFFF:
                steps.append(["blank", val])
            else:
                if op & 0xFFF >= nframes:
                    if [k for k in steps if k[1] == 0xFFFF]:
                        break                    # it never gets past a picture that stays for good
                    return anims                 # ran past the end of the table
                steps.append([op & 0xFFF, val] + ([op >> 14] if op >> 14 else []))
        anims.append(steps)
    return anims

def rgba(v):
    return [(v >> s & 31) * 255 // 31 for s in (0, 5, 10)] + [255]

def draw(frame, tex, colours, pick):
    parts = []
    for c, x, y, flip in frame:
        if c not in tex:
            return None
        im = pixels(tex[c])
        if flip & 1: im = im[:, ::-1]
        if flip & 2: im = im[::-1]
        parts.append((im, x, y, pick(tex[c])))
    x0, y0 = min(p[1] for p in parts), min(p[2] for p in parts)
    x1 = max(p[1] + p[0].shape[1] for p in parts)
    y1 = max(p[2] + p[0].shape[0] for p in parts)
    out = np.zeros((y1 - y0, x1 - x0, 4), np.uint8)
    for im, x, y, base in parts:
        s = out[y - y0:y - y0 + im.shape[0], x - x0:x - x0 + im.shape[1]]
        k = im != 0
        s[k] = colours[base:base + 256][im][k]
    return out

def sheet(pics, width=1200):
    width = max([width] + [p.shape[1] for p in pics])
    x = y = row = 0
    at = []
    for p in pics:
        h, w = p.shape[:2]
        if x + w > width:
            x, y, row = 0, y + row + 4, 0
        at.append((x, y))
        x, row = x + w + 4, max(row, h)
    out = np.full((max(1, y + row), width, 4), (70, 70, 90, 255), np.uint8)
    for p, (x, y) in zip(pics, at):
        s = out[y:y + p.shape[0], x:x + p.shape[1]]
        k = p[..., 3] > 0
        s[k] = p[k]
    return Image.fromarray(out)

def save(out, name, tex, palettes, frames, anims, pick, note=""):
    colours = np.zeros((2048, 4), np.uint8)
    colours[:, 3] = 255
    for start, vals in palettes:
        for i, v in enumerate(vals):
            colours[(start + i) & 2047] = rgba(v)
    pics, missing = [], 0
    for f in frames or [[[c, 0, 0, 0]] for c in sorted(tex)]:
        if not f:
            continue
        p = draw(f, tex, colours, pick)
        if p is None: missing += 1
        else: pics.append(p)
    folder = os.path.join(out, "sprites", name)
    os.makedirs(folder, exist_ok=True)
    sheet(pics).save(os.path.join(folder, "FRAMES.png"))
    blob, table = bytearray(), {}
    for c in sorted(tex):
        t = tex[c]
        table[str(c)] = {"w": t["w"], "h": t["h"], "bpp": t["bpp"], "colours": t["colours"],
                         "first_colour": pick(t), "offset": len(blob)}
        blob += t["data"]
    with open(os.path.join(folder, "TEXTURES.BIN"), "wb") as o:
        o.write(blob)
    info = {"note": note,
            "palettes": [{"first_colour": s, "bgr555": v} for s, v in palettes],
            "textures": table, "frames": frames, "animations": anims}
    with open(os.path.join(folder, "SPRITE.JSON"), "w") as o:
        json.dump(info, o, separators=(",", ":"))
    four = sum(len(t["data"]) for t in tex.values() if t["bpp"] == 4)
    print("%-16s %4d textures %4d frames %3d anims %4d KB 4bpp %4d KB 8bpp%s" % (
        name, len(tex), len(frames), len(anims), four // 1024, (len(blob) - four) // 1024,
        "  MISSING %d" % missing if missing else ""), flush=True)

def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1:3]
    raw = os.path.join(out, "raw")
    read = lambda *p: open(os.path.join(*p), "rb").read()
    sh2.P, sh2.A = read(raw, "SHINOBI.PPB"), read(src, "files", "A.BIN")

    def memory(stage, files):
        v = bytearray(0x80000)
        d = read(raw, "STAGE%s.SPR" % STAGES[stage])
        v[:len(d)] = d
        for kind, addr, name in files:
            if name and kind != 2 and addr >= VRAM:
                d = read(raw, name)
                v[addr - VRAM:addr - VRAM + len(d)] = d
        return v

    def textures(stage, tex, files, base):
        v = memory(stage, files)
        return {c - base: cut(v, off, w, h, m) for c, w, h, m, off in tex}

    # Player: one texture per frame, streamed from SHOU.CHR
    blocks = sorted(glob.glob(os.path.join(raw, "SHOU.CHR", "*.BIN")))
    recs = [(u(PLAYER_FRAMES + 8 * i), u(PLAYER_FRAMES + 8 * i + 4, 2), u(PLAYER_FRAMES + 8 * i + 6, 2))
            for i in range(507)]
    order = sorted({r[0] for r in recs if r[1]})
    if len(order) != len(blocks):
        sys.exit("player frame table and SHOU.CHR do not match")
    tex = {i: cut(read(blocks[order.index(a)]), 0, w, h, 32) for i, (a, w, h) in enumerate(recs) if w}
    pal = [(0x400, [u(u(PLAYER_PALETTES) + 2 * i, 2) for i in range(256)])]
    frames = [[p for p in f if p[0] in tex] for f in read_frames(0x060A5314)]
    save(out, "PLAYER", tex, pal, frames, read_anims(0x060CA690, len(frames)), lambda t: 0x400)

    # HUD, items and effects shared by all stages
    t, pal, files = run_loader(HUD_LOADER, 0)
    frames = read_frames(0x060AD3EA)
    save(out, "COMMON", textures(12, t, files, t[0][0]), pal, frames,
         read_anims(0x060D81B0, len(frames)), lambda t: 0x700, "4-bit palette choice not settled")

    done = set()
    for stage in range(18):
        for slot in range(5):
            e = u(ENEMY_SLOTS + 10 * stage + 2 * slot, 2)
            if e > 0x100 or e in done or not u(ENEMY_LOADERS + 4 * e):
                continue
            done.add(e)
            t, pal, files = run_loader(u(ENEMY_LOADERS + 4 * e), stage)
            base = t[0][0]
            first = textures(stage, t, files, base)
            small = [s for s, v in pal if len(v) == 16]
            large = [s for s, v in pal if len(v) > 16]
            half = [s for s, v in pal if len(v) == 128]
            def pick(t):
                if t["bpp"] == 4: return (small or large)[0]
                return (half or large or small)[0] if t["colours"] == 128 else (large or small)[0]
            frames = read_frames(u(ENEMY_ANIMS + 8 * e))
            anims = read_anims(u(ENEMY_ANIMS + 8 * e + 4), len(frames))
            name = "E%02d_%s" % (e, NAMES.get(e, "ENEMY"))
            if e not in PHASES:
                save(out, name, first, pal, frames, anims, pick)
                continue
            sets = [first]
            for fn in PHASES[e][1]:
                t, _, files = run_loader(fn, PHASES[e][0])
                sets.append({**first, **textures(PHASES[e][0], t, files, base)})
            for n, tset in enumerate(sets):
                own = [f if phase_of(e, i, f, frames) == n else [] for i, f in enumerate(frames)]
                save(out, "%s_P%d" % (name, n + 1), tset, pal, own, anims, pick,
                     "frames of other phases are left empty")

    # Sakyou has a loader of his own
    t, pal, files = run_loader(0x06089AE8, 5)
    frames = read_frames(u(ENEMY_ANIMS + 8 * 33))
    d = read(raw, "SAKYOU.PBC")
    tex = {c: cut(d, off - t[0][4], w, h, m) for c, w, h, m, off in t}
    save(out, "E33_SAKYOU", tex, pal, frames, read_anims(u(ENEMY_ANIMS + 8 * 33 + 4), len(frames)),
         lambda t: 0x80 if t["bpp"] == 4 else 0)

    for stage, s in enumerate(STAGES):
        t, _, files = run_loader(OBJECT_LOADER, stage)
        m = read(raw, "STAGE%s.MAP" % s)
        pal = [(0, list(struct.unpack(">768H", m[0xC00:0x1200])))]
        bank, p8, p4 = OBJECTS[s]
        frames = read_frames(bank) if bank else []
        save(out, "OBJ_" + s, textures(stage, t, files, t[0][0]), pal, frames, [],
             lambda t: (p8 if t["bpp"] == 8 or p4 is None else p4) * 16,
             "palette chosen by eye" + ("" if p4 is not None else "; 4-bit palette not settled"))

def phase_of(e, i, f, frames):
    hi = max([p[0] for p in f] or [0])
    if e == 6:
        return 0 if i < 33 or 161 <= i < 174 else 1 if i < 220 else 2      # 161: the stone he breaks
    if e == 24:
        return 0 if i < 43 or i == 64 or i >= 86 else 1
    if e == 31:                                  # second pass over 1..89 is phase 2
        seen = next(k for k in range(100, len(frames)) if frames[k] and frames[k][0][0] == 1)
        return 1 if i >= seen and hi < 90 else 0
    if e == 21:
        reset = next(k for k in range(100, len(frames)) if frames[k] and frames[k][-1][0] == 10
                     and frames[k][0][0] == 5)
        if i < reset or hi > 98: return 1
        return 0 if reset + 17 <= i < reset + 30 else 2

if __name__ == "__main__":
    main()
