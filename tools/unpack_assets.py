#!/usr/bin/env python3
"""Step 2 of the Shinobi-X PS1 port: unpack and split the game data.

usage: python unpack_assets.py <extracted folder> <output folder> [file name prefix]
needs: pip install numpy pillow

Writes:  raw/      unpacked files (SHOU.CHR becomes a numbered folder)
         sound/    SEQ / TON / EXB pieces of every .SND
         stages/   stages.json and one PNG per stage layer
"""
import sys, os, glob, json, struct
import numpy as np
from PIL import Image
from lzss import unpack
import stage_layers

KINDS = {0: "TON", 1: "SEQ", 2: "EXB"}

def save(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as o:
        o.write(data)

def blocks(d, p, tagged):
    out = []
    while p + 6 <= len(d):
        tag = None
        if tagged:
            tag, = struct.unpack_from(">H", d, p)
            p += 2
        data, p = unpack(d, p)
        out.append((tag, data))
    if p != len(d):
        print("   note: %d bytes left over" % (len(d) - p))
    return out

def render(stage, info, m, chars):
    pal = np.frombuffer(m[0xC00:0x1200], ">u2").astype(int).reshape(3, 256)
    rgb = np.stack([(pal >> s & 31) * 255 // 31 for s in (0, 5, 10)], -1).astype(np.uint8)
    chars = np.frombuffer(chars, np.uint8)
    offs = struct.unpack_from(">3I", m, 0x1200)
    pics, used = [], []
    for i, L in enumerate(info["layers"]):
        W, H = L["blocks_w"], L["blocks_h"]
        im = np.zeros((H * 512, W * 512), np.uint8)
        tiles, stray = set(), []
        for k, b in enumerate(L["cells"]):
            if b == 255:
                continue
            o = 0x1220 + offs[i] + b * 0x800
            words = np.frombuffer(m[o:o + 0x800], ">u2").astype(int)
            if len(words) != 1024:
                sys.exit("%s layer %d: block %d is outside the MAP file" % (stage, i, b))
            for q, v in enumerate(words):
                a = ((int(v) & 0xFFE) << 2 | i << 12) * 32     # OR, as the game does
                if a + 256 > len(chars):         # points past the tile data
                    stray.append((b, q, int(v)))
                    continue
                t = chars[a:a + 256].reshape(2, 2, 8, 8).swapaxes(1, 2).reshape(16, 16)
                tiles.add(t.tobytes())
                if v & 0x8000: t = t[:, ::-1]
                if v & 0x4000: t = t[::-1]
                y, x = k // W * 512 + q // 32 * 16, k % W * 512 + q % 32 * 16
                im[y:y + 16, x:x + 16] = t
        pics.append(np.dstack([rgb[L["palette"]][im], (im != 0).astype(np.uint8) * 255]))
        used.append(len(tiles))
        if stray:
            print("   note: %s layer %d: %d tiles outside the tile data, values %s" % (
                stage, i, len(stray), sorted({hex(x[2]) for x in stray})[:12]))
    return pics, used

def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    src, out = os.path.join(sys.argv[1], "files"), sys.argv[2]
    only = sys.argv[3] if len(sys.argv) == 4 else ""
    prog, _ = unpack(open(os.path.join(src, "SHINOBI.PPB"), "rb").read())
    stages = stage_layers.read_all(prog)
    os.makedirs(os.path.join(out, "stages"), exist_ok=True)
    with open(os.path.join(out, "stages", "stages.json"), "w") as o:
        json.dump(stages, o, indent=1)

    for path in sorted(glob.glob(os.path.join(src, "*"))):
        name = os.path.basename(path)
        stem, ext = os.path.splitext(name)
        if not name.startswith(only) or ext not in (".PPB", ".PBC", ".CHR", ".MAP", ".SPR", ".SND"):
            continue
        d = open(path, "rb").read()
        if ext == ".SND":
            for tag, data in blocks(d, 0x80, True):
                save(os.path.join(out, "sound", stem, "BANK%d.%s" % (tag & 15, KINDS[tag >> 8])), data)
            save(os.path.join(out, "sound", stem, "AREA.MAP"), d[:0x80])
        else:
            got = blocks(d, 0, False)
            for i, (_, data) in enumerate(got):
                sub = name if len(got) == 1 else os.path.join(name, "%04d.BIN" % i)
                save(os.path.join(out, "raw", sub), data)
        print(name, flush=True)

    for stage in sorted(stages):
        if not stage.startswith(only):
            continue
        raw = [open(os.path.join(out, "raw", stage + e), "rb").read() for e in (".MAP", ".CHR")]
        pics, used = render(stage, stages[stage], *raw)
        for i, p in enumerate(pics):
            Image.fromarray(p).save(os.path.join(out, "stages", "%s_LAYER%d.png" % (stage, i)))
        print("%s  distinct tiles per layer: %s" % (stage, used), flush=True)

main()
