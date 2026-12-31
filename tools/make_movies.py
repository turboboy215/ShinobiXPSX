#!/usr/bin/env python3
"""Step 7 of the Shinobi-X PS1 port: turn the Saturn's movies into PlayStation .STR files.

usage: python make_movies.py <extracted folder> <output folder> [names, e.g. OPENING TITLE] [--avi <folder>]

The movies are Sega FILM files: Cinepak pictures and 16-bit sound. A .STR has 2336 bytes for each
sector (type="str" for mkpsxiso) and is read at double speed: 24 pictures a second, 320 wide and as
high as the original, so the shape stays right. The sound is XA, 37800 Hz, mono.

--avi also writes uncompressed 24-bit .AVI files of the same size, for the PSY-Q movie converter
or any other program. They are big: 5 MB for each second.
"""
import sys, os, glob, struct
import numpy as np

FPS = 24
WIDTH = 320

# ---- the FILM file ----------------------------------------------------------------------------

def read_film(path):
    """-> width, height, [(picture number, data)], sound, rate"""
    with open(path, "rb") as f:
        d = f.read()
    if d[:4] != b"FILM":
        sys.exit(path + " is not a FILM file")
    base, = struct.unpack_from(">I", d, 4)
    p, pictures, sound, w, h, rate, channels, bits = 16, [], [], 0, 0, 0, 1, 16
    while p < base:
        tag, size = d[p:p + 4], struct.unpack_from(">I", d, p + 4)[0]
        if tag == b"FDSC":
            h, w = struct.unpack_from(">II", d, p + 12)
            channels, bits, _, rate = struct.unpack_from(">BBBH", d, p + 21)
        elif tag == b"STAB":
            clock, count = struct.unpack_from(">II", d, p + 8)
            for i in range(count):
                at, n, time, _ = struct.unpack_from(">IIII", d, p + 16 + 16 * i)
                part = d[base + at:base + at + n]
                if time == 0xFFFFFFFF: sound.append(part)
                else: pictures.append((round((time & 0x7FFFFFFF) * FPS / clock), part))
        p += max(size, 8)
    s = b"".join(sound)
    if channels == 1 and bits == 16:
        x = np.frombuffer(s[:len(s) // 2 * 2], ">i2").astype(np.float32)
    elif channels == 1:
        x = np.frombuffer(s, np.int8).astype(np.float32) * 256
    else:                                            # left and right take turns, part by part
        x = np.concatenate([np.frombuffer(q[:len(q) // 4 * 4], ">i2").reshape(2, -1).astype(np.float32).mean(0) for q in sound])
    return w, h, pictures, x, rate

# ---- Cinepak ------------------------------------------------------------------------------------

class Cinepak:
    """The picture is made of 4 x 4 blocks. Each is one code for all of it (V1: every pixel of the
    code twice as big) or four codes (V4). A code has 2 x 2 brightnesses and one colour"""
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.rgb = np.zeros((h // 4, w // 4, 4, 4, 3), np.uint8)
        self.books = [[np.zeros((256, 2, 2, 3), np.uint8) for _ in range(2)] for _ in range(32)]    # V4, V1

    def codebook(self, book, d, partial, grey):
        n, p, i = (4 if grey else 6), 0, 0
        if not partial:
            k = min(len(d) // n, 256)
            where, raw = np.arange(k), np.frombuffer(d[:k * n], np.uint8).reshape(k, n)
        else:
            where, rows = [], []
            while p + 4 <= len(d) and i < 256:
                flags, = struct.unpack_from(">I", d, p)
                p += 4
                for b in range(31, -1, -1):
                    if flags >> b & 1 and p + n <= len(d):
                        where.append(i)
                        rows.append(d[p:p + n])
                        p += n
                    i += 1
            if not where:
                return
            raw = np.frombuffer(b"".join(rows), np.uint8).reshape(len(rows), n)
        y = raw[:, :4].astype(np.int32)
        c = raw[:, 4:].astype(np.int8).astype(np.int32) if n == 6 else np.zeros((len(raw), 2), np.int32)
        u, v = c[:, :1], c[:, 1:]
        full = np.stack([y + 2 * v, y - (u >> 1) - v, y + 2 * u], 2)
        book[np.asarray(where)] = np.clip(full, 0, 255).astype(np.uint8).reshape(-1, 2, 2, 3)

    def vectors(self, books, d, kind, y0, y1):
        wide = self.w // 4
        total = (y1 - y0) // 4 * wide
        area = self.rgb[y0 // 4:y1 // 4].reshape(-1, 4, 4, 3)    # a view: changes go to the picture
        if kind == 0x32:
            one = np.frombuffer(d[:total], np.uint8)
            at1, four, at4 = np.arange(len(one)), None, None
        else:
            at1, one, at4, four = [], [], [], []
            p, bit, flags, n = 0, 0, 0, len(d)
            for i in range(total):
                if kind == 0x31:                     # is there anything new here?
                    bit >>= 1
                    if not bit:
                        if p + 4 > n: break
                        flags, bit = int.from_bytes(d[p:p + 4], "big"), 0x80000000
                        p += 4
                    if not flags & bit:
                        continue
                bit >>= 1
                if not bit:
                    if p + 4 > n: break
                    flags, bit = int.from_bytes(d[p:p + 4], "big"), 0x80000000
                    p += 4
                if flags & bit:
                    if p + 4 > n: break
                    at4.append(i)
                    four.append(d[p:p + 4])
                    p += 4
                else:
                    if p >= n: break
                    at1.append(i)
                    one.append(d[p])
                    p += 1
        if len(at1):
            area[np.asarray(at1)] = books[1][np.asarray(one)].repeat(2, 1).repeat(2, 2)
        if at4:
            c = books[0][np.frombuffer(b"".join(four), np.uint8).reshape(-1, 4)]        # n, 4, 2, 2, 3
            top, low = np.concatenate([c[:, 0], c[:, 1]], 2), np.concatenate([c[:, 2], c[:, 3]], 2)
            area[np.asarray(at4)] = np.concatenate([top, low], 1)

    def decode(self, d):
        if len(d) < 10:
            return self.picture()
        flags, strips, p = d[0], struct.unpack_from(">H", d, 8)[0], 10
        size = int.from_bytes(d[1:4], "big")
        if size != len(d) and (not size or len(d) % size):      # Sega's files have 2 or 6 bytes more here
            p += 6 if d[10:16] == b"\xFE\0\0\x06\0\0" else 2
        y0 = 0
        for s in range(min(strips, 32)):
            if p + 12 > len(d):
                break
            _, size, top, _, bottom, _ = struct.unpack_from(">6H", d, p)
            if not top:
                top, bottom = y0, y0 + bottom
            if s and not flags & 1:                 # begins with the codes of the strip above
                self.books[s] = [b.copy() for b in self.books[s - 1]]
            q, end = p + 12, min(p + max(size, 12), len(d))
            while q + 4 <= end:
                kind, n = d[q], int.from_bytes(d[q + 1:q + 4], "big")
                part = d[q + 4:min(q + max(n, 4), end)]
                if 0x20 <= kind <= 0x27: self.codebook(self.books[s][kind >> 1 & 1], part, kind & 1, kind & 4)
                elif 0x30 <= kind <= 0x32: self.vectors(self.books[s], part, kind, top, min(bottom, self.h))
                q += max(n, 4)
            p, y0 = p + max(size, 12), bottom
        return self.picture()

    def picture(self):
        return self.rgb.transpose(0, 2, 1, 3, 4).reshape(self.h, self.w, 3)

# ---- the PlayStation's pictures --------------------------------------------------------------------
# Blocks of 8 x 8 as in JPEG. A macroblock is 16 x 16 pixels: Cr, Cb, and four of brightness

QUANT = np.array([2, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38,
                  22, 22, 26, 27, 29, 34, 37, 40, 22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58,
                  26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83], np.float32)
ZIGZAG = sorted(range(64), key=lambda i: (i // 8 + i % 8, i // 8 if (i // 8 + i % 8) & 1 else i % 8))
DCT = np.array([[np.sqrt((1 if k else .5) / 4) * np.cos((2 * n + 1) * k * np.pi / 16) for n in range(8)] for k in range(8)], np.float32)

# (length without the sign, first code, [(zeros before it, level), ...])
CODES = [(2, 3, "0,1"), (3, 3, "1,1"), (4, 4, "0,2 2,1"), (5, 5, "0,3 4,1 3,1"), (6, 4, "7,1 6,1 1,2 5,1"),
         (7, 4, "2,2 9,1 0,4 8,1"), (8, 0x20, "13,1 0,6 12,1 11,1 3,2 1,3 0,5 10,1"),
         (10, 8, "16,1 5,2 0,7 2,3 1,4 15,1 14,1 4,2"),
         (12, 0x10, "0,11 8,2 4,3 0,10 2,4 7,2 21,1 20,1 0,9 19,1 18,1 1,5 3,3 0,8 6,2 17,1"),
         (13, 0x10, "10,2 9,2 5,3 3,4 2,5 1,7 1,6 0,15 0,14 0,13 0,12 26,1 25,1 24,1 23,1 22,1"),
         (14, 0x10, " ".join("0,%d" % i for i in range(31, 15, -1))),
         (15, 0x10, " ".join("0,%d" % i for i in range(40, 31, -1)) + " " + " ".join("1,%d" % i for i in range(14, 7, -1))),
         (16, 0x10, "1,18 1,17 1,16 1,15 6,3 16,2 15,2 14,2 13,2 12,2 11,2 31,1 30,1 29,1 28,1 27,1")]
LENGTH, CODE = np.full((64, 1024), 22, np.int32), np.zeros((64, 1024), np.int64)
for _run in range(64):                               # the long way: 000001, run, level
    CODE[_run] = 1 << 16 | _run << 10 | np.arange(1024)
for _n, _first, _list in CODES:
    for _i, _pair in enumerate(_list.split()):
        _run, _level = map(int, _pair.split(","))
        for _sign, _v in enumerate((_level, -_level)):
            LENGTH[_run, _v & 1023], CODE[_run, _v & 1023] = _n + 1, (_first + _i) << 1 | _sign

def blocks(rgb):
    """picture -> coefficients of all blocks in the order the PlayStation wants, zigzag"""
    h, w = rgb.shape[:2]
    c = rgb.astype(np.float32)
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    y = .299 * r + .587 * g + .114 * b
    half = lambda v: v.reshape(h // 2, 2, w // 2, 2).mean((1, 3))
    cr, cb = half((r - y) * .713), half((b - y) * .564)
    cut = lambda v: v.reshape(v.shape[0] // 8, 8, v.shape[1] // 8, 8).transpose(2, 0, 1, 3)       # column, row, 8, 8
    y = cut(y - 128)
    mb = np.stack([cut(cr), cut(cb), y[0::2, 0::2], y[1::2, 0::2], y[0::2, 1::2], y[1::2, 1::2]], 2).reshape(-1, 8, 8)
    f = DCT @ mb @ DCT.T
    return f.reshape(-1, 64)[:, ZIGZAG] * 8 / QUANT[ZIGZAG]

def frame_bits(f, scale):
    """-> lengths and codes for every place that has one"""
    q = np.rint(f / scale)
    q[:, 0] = np.rint(f[:, 0] / 8)
    q = np.clip(q, -512, 510).astype(np.int32)
    n = len(q)
    length, code = np.zeros((n, 65), np.int32), np.zeros((n, 65), np.int64)
    length[:, 0], code[:, 0] = 10, q[:, 0] & 1023
    length[:, 64], code[:, 64] = 2, 2                # end of the block
    row, col = np.nonzero(q[:, 1:])
    col = col + 1
    before = np.zeros_like(col)
    before[1:] = np.where(row[1:] == row[:-1], col[:-1], 0)
    level = q[row, col] & 1023
    length[row, col], code[row, col] = LENGTH[col - before - 1, level], CODE[col - before - 1, level]
    return length, code

def encode_frame(f, room, scale):
    """The finest scale that fits into this many bytes. Begins with the last picture's"""
    room = (room - 8) * 8 - 10 - 32
    def fits(s):
        length, code = frame_bits(f, s)
        return (length, code) if length.sum() <= room and (length > 0).sum() < MOST_CODES else None
    got = fits(scale)
    if got:
        while scale > 1:
            finer = fits(scale - 1)
            if not finer: break
            scale, got = scale - 1, finer
    else:
        while not got and scale < 63:
            scale += 1
            got = fits(scale)
        if not got: sys.exit("a picture does not fit")
    length, code = got
    k = length > 0
    length, code = np.append(length[k], 10), np.append(code[k], 0x1FF)
    shift = length[:, None] - 1 - np.arange(22)
    bits = (code[:, None] >> np.maximum(shift, 0) & 1).astype(np.uint8)[shift >= 0]
    data = np.packbits(np.concatenate([bits, np.zeros(-len(bits) % 32, np.uint8)]))
    data = data.reshape(-1, 2)[:, ::-1].tobytes()    # 16-bit words
    words = (len(length) + 1 + 63 & ~63) >> 1        # what the MDEC gets: one 16-bit code each, the scale is in the first
    return struct.pack("<4H", words, 0x3800, scale, 2) + data, scale

MOST_CODES = 34000                                   # room for the unpacked codes in MOVIE.C

# ---- XA sound --------------------------------------------------------------------------------------------

FILTERS = np.array([(0, 0), (60, 0), (115, -52), (98, -55)], np.float64) / 64

def xa_units(x):
    """4-bit ADPCM. x: (n, 28) samples. Many places of the sound are done side by side, and each
    begins with the real samples before it; the difference dies away after a few"""
    n = len(x)
    lanes = min(n, 256)
    each = -(-n // lanes)
    x = np.concatenate([x, np.zeros((lanes * each - n, 28))]).reshape(lanes, each, 28)
    ends = np.concatenate([np.zeros((1, 2)), x[:-1, -1, 26:]])
    s2, s1 = ends[:, 0].copy(), ends[:, 1].copy()
    head, out = np.zeros((lanes, each), np.uint8), np.zeros((lanes, each, 28), np.uint8)
    L = np.arange(lanes)
    for u in range(each):
        w = x[:, u]
        a = np.concatenate([s2[:, None], s1[:, None], w], 1)
        guess = np.abs(w[None] - FILTERS[:, 0, None, None] * a[None, :, 1:-1] - FILTERS[:, 1, None, None] * a[None, :, :-2]).max(2)
        filt = guess.argmin(0)
        peak = guess[filt, L]
        shift = np.clip(12 - np.ceil(np.log2(np.maximum(peak, 1) / 7)), 0, 12).astype(int)
        best = None
        for sh in (shift, np.maximum(shift - 1, 0)):                       # one step coarser, in case it runs over
            step = 2.0 ** (12 - sh)
            p1, p2, err, q = s1.copy(), s2.copy(), np.zeros(lanes), np.zeros((lanes, 28), int)
            for i in range(28):
                g = p1 * FILTERS[filt, 0] + p2 * FILTERS[filt, 1]
                q[:, i] = np.clip(np.rint((w[:, i] - g) / step), -8, 7)
                v = np.clip(np.rint(g + q[:, i] * step), -32768, 32767)
                err += (v - w[:, i]) ** 2
                p2, p1 = p1, v
            if best is None:
                best = [err, sh, q, p1, p2]
            else:
                k = err < best[0]
                best = [np.where(k if a.ndim == 1 else k[:, None], b, a) for a, b in zip(best, (err, sh, q, p1, p2))]
        _, sh, q, s1, s2 = best
        head[:, u], out[:, u] = filt << 4 | sh, q & 15
    return head.reshape(-1)[:n], out.reshape(-1, 28)[:n]

def xa_sectors(x):
    """mono, 37800 Hz: 18 groups of 8 units in a sector"""
    size = 18 * 8 * 28
    x = np.concatenate([x, np.zeros(-len(x) % size)])
    head, q = xa_units(x.reshape(-1, 28))
    head, q = head.reshape(-1, 8), q.reshape(-1, 8, 28)
    group = np.zeros((len(head), 128), np.uint8)
    for i, k in enumerate((0, 1, 2, 3, 0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7)):
        group[:, i] = head[:, k]
    for k in range(4):
        group[:, 16 + k::4] = q[:, 2 * k] | q[:, 2 * k + 1] << 4
    return [g.tobytes() + bytes(20) for g in group.reshape(-1, 18 * 128)]

def resample(x, rate, to):
    n = int(len(x) * to / rate)
    k = np.arange(-24, 25)
    up = np.zeros(len(x) * 2)                        # twice as many first, so that the straight lines are short
    up[::2] = x
    h = np.sinc(k / 2) * np.hamming(49)
    return np.interp(np.arange(n) * 2 * rate / to, np.arange(len(up)), np.convolve(up, h, "same"))

# ---- the .STR ----------------------------------------------------------------------------------------------

SOUND_EVERY = 16                                     # sectors
def write_str(path, frames, count, h, sound, rate):
    """frames: makes the pictures one after another"""
    pcm = xa_sectors(np.clip(resample(sound, rate, 37800), -32768, 32767)) if len(sound) else []
    video = struct.pack("8B", 1, 0, 0x48, 0, 1, 0, 0x48, 0)
    audio = struct.pack("8B", 1, 0, 0x64, 0, 1, 0, 0x64, 0)
    sectors, scale, total, at = 0, 4, 0, 0
    with open(path, "wb") as f:
        def emit(b):
            nonlocal sectors
            f.write(b)
            sectors += 1
        def sound_turn():
            nonlocal at
            while sectors % SOUND_EVERY == SOUND_EVERY - 1:
                emit(audio + (pcm[at] if at < len(pcm) else bytes(2324)) + bytes(4))
                at += 1
        for i, rgb in enumerate(frames):
            due = 150 * (i + 1) // FPS               # double speed: 150 sectors a second
            due -= due // SOUND_EVERY
            n = due - total
            total = due
            data, scale = encode_frame(blocks(rgb), n * 2016, scale)
            for k in range(n):
                sound_turn()
                head = struct.pack("<4H2I2H", 0x160, 0x8001, k, n, i + 1, len(data), WIDTH, h) + data[:4] + struct.pack("<I", count) + bytes(4)   # count: for MOVIE.C
                emit(video + head + data[k * 2016:k * 2016 + 2016].ljust(2016, b"\0") + bytes(280))
            if i % 100 == 0:
                print("\r   %d of %d pictures" % (i, count), end="", flush=True)
        while at < len(pcm) and sectors % SOUND_EVERY:    # what is left of the sound
            emit(video[:2] + b"\x08" + video[3:6] + b"\x08\0" + bytes(2328)) if sectors % SOUND_EVERY != SOUND_EVERY - 1 else sound_turn()
    print("\r%-10s %4d pictures %d x %d, %.1f MB" % (os.path.basename(path), count, WIDTH, h, sectors * 2336 / 1e6))

def write_avi(path, frames, count, h, sound, rate):
    size = WIDTH * h * 3
    x = np.clip(sound, -32768, 32767).astype("<i2").tobytes()
    def chunk(t, b): return t + struct.pack("<I", len(b)) + b + bytes(len(b) & 1)
    def lst(t, b): return chunk(b"LIST", t + b)
    head = lst(b"hdrl", chunk(b"avih", struct.pack("<14I", 1000000 // FPS, size * FPS + rate * 2, 0, 0x10, count, 0, 2, size, WIDTH, h, 0, 0, 0, 0)) +
        lst(b"strl", chunk(b"strh", b"vidsDIB " + struct.pack("<I2H8I4H", 0, 0, 0, 0, 1, FPS, 0, count, size, 0xFFFFFFFF, 0, 0, 0, WIDTH, h)) +
            chunk(b"strf", struct.pack("<IiiHHIIiiII", 40, WIDTH, h, 1, 24, 0, size, 0, 0, 0, 0))) +
        lst(b"strl", chunk(b"strh", b"auds\0\0\0\0" + struct.pack("<I2H8I4H", 0, 0, 0, 0, 1, rate, 0, len(x) // 2, rate, 0xFFFFFFFF, 2, 0, 0, 0, 0)) +
            chunk(b"strf", struct.pack("<HHIIHHH", 1, 1, rate, rate * 2, 2, 16, 0))))
    with open(path, "wb") as f:
        f.write(b"RIFF\0\0\0\0AVI " + head)
        movi, index, at = f.tell(), b"", 4
        f.write(b"LIST\0\0\0\0movi")
        for i, rgb in enumerate(frames):
            for tag, b in ((b"00db", rgb[::-1, :, ::-1].tobytes()), (b"01wb", x[i * rate // FPS * 2:(i + 1) * rate // FPS * 2])):
                index += tag + struct.pack("<3I", 0x10, at, len(b))
                f.write(tag + struct.pack("<I", len(b)) + b)
                at += 8 + len(b)
        end = f.tell()
        f.write(chunk(b"idx1", index))
        whole = f.tell()
        f.seek(4); f.write(struct.pack("<I", whole - 8))
        f.seek(movi + 4); f.write(struct.pack("<I", end - movi - 8))
    print("%-10s %.0f MB" % (os.path.basename(path), whole / 1e6))

def movie(path):
    """-> a function that makes all pictures at 24 a second, how many, height, sound, rate"""
    w, h, pictures, sound, rate = read_film(path)
    if w != WIDTH or h % 16:
        sys.exit("%s is %d x %d" % (path, w, h))
    first = pictures[0][0]
    count = max(pictures[-1][0] - first + 1, int(len(sound) * FPS / max(rate, 1)))
    def frames():
        c, k, rgb = Cinepak(w, h), 0, None
        for i in range(count):
            while k < len(pictures) and pictures[k][0] - first <= i:
                rgb = c.decode(pictures[k][1])
                k += 1
            yield rgb
    return frames, count, h, sound, rate

def main():
    args = sys.argv[1:]
    avi = None
    if "--avi" in args:
        i = args.index("--avi")
        avi = args[i + 1] if i + 1 < len(args) else sys.exit(__doc__)
        del args[i:i + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    src, out = args[:2]
    names = args[2:] or sorted(os.path.basename(p)[:-4] for p in glob.glob(os.path.join(src, "files", "*.CPK")))
    os.makedirs(out, exist_ok=True)
    for n in names:
        frames, count, h, sound, rate = movie(os.path.join(src, "files", n + ".CPK"))
        if avi:
            os.makedirs(avi, exist_ok=True)
            write_avi(os.path.join(avi, n + ".AVI"), frames(), count, h, sound, rate)
        write_str(os.path.join(out, n + ".STR"), frames(), count, h, sound, rate)

if __name__ == "__main__":
    main()
