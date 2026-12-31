#!/usr/bin/env python3
"""Step 6 of the Shinobi-X PS1 port: PlayStation sound files.

usage: python make_ps1_sound.py <extracted folder> <converted folder> <output folder> [stages, e.g. 7_1 1_1]
       (run extract_sound.py first). Without stages it makes all of them. MENU = only the
       effects that the title screen and the options menu need

Reads the .WAV files and SOUND.JSON that extract_sound.py wrote, so a changed .WAV is used too.
Writes:  STxx.VH, STxx.VB   the instruments of the music and the effects, in one bank
         STxx.SEQ           the stage's music
         STxx.SFX           the effects: 128 offsets (sounds 0x100-0x13F and 0x200-0x23F), then a small SEQ for each.
                            The offsets from 120 on belong to no sound. There are the numbers for the echo
"""
import sys, os, json, struct, math
import numpy as np
import extract_sound as es

# ---- samples ----------------------------------------------------------------------

def read_wav(path):
    """-> samples, rate, key with fraction, loop start or None"""
    with open(path, "rb") as f:
        d = f.read()
    p, x, rate, key, loop = 12, None, 44100, 60.0, None
    while p < len(d) - 8:
        n, = struct.unpack_from("<I", d, p + 4)
        b = d[p + 8:p + 8 + n]
        if d[p:p + 4] == b"fmt ":
            kind, channels, rate = struct.unpack_from("<HHI", b)
            if kind != 1 or channels != 1 or struct.unpack_from("<H", b, 14)[0] != 16:
                sys.exit(path + ": must be 16-bit mono")
        elif d[p:p + 4] == b"data":
            x = np.frombuffer(b[:n // 2 * 2], "<i2").astype(float)
        elif d[p:p + 4] == b"smpl":
            v = struct.unpack_from("<9I", b)
            key = v[3] + v[4] / 2 ** 32
            if v[7]:
                loop = struct.unpack_from("<6I", b, 36)[2]
        p += 8 + n + (n & 1)
    return x, rate, key, loop

def stretch(x, n):
    """the same sound in n samples"""
    if n == len(x):
        return x
    if n < len(x):                                   # take out what would fold back
        k = np.arange(-24, 25)
        c = n / len(x) * .95
        h = np.sinc(k * c) * np.hamming(49)
        x = np.convolve(x, h / h.sum(), "same")
    return np.interp(np.arange(n) * len(x) / n, np.arange(len(x)), x)

def fit(x, key, loop):
    """The PlayStation's samples come in blocks of 28, and a loop has to begin and end with a block"""
    if loop is None:
        return np.concatenate([x, np.zeros(-len(x) % 28)]), key, None
    head, body = x[:loop], x[loop:]
    best = None
    for times in range(1, 60):
        n = len(body) * times
        if times > 1 and n > 2800:
            break
        m = max(1, round(n / 28)) * 28
        cost = abs(math.log2(m / n)) * 1200 + n / 400   # cents, and memory
        if best is None or cost < best[0]:
            best = cost, times, m
    _, times, m = best
    r = m / (len(body) * times)
    body = np.tile(body, times)
    n = round(len(head) * r)
    x = np.concatenate([stretch(head, n) if n else head[:0], stretch(np.concatenate([body, body[:64]]), m + round(64 * r))[:m]])
    x = np.concatenate([np.zeros(-n % 28), x])
    return x, key - 12 * math.log2(r), n + -n % 28

FILTERS = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]

def encode(x, loop):
    """PlayStation ADPCM: 16 bytes for 28 samples"""
    out = bytearray(16)
    x = np.clip(np.round(x), -32768, 32767).astype(int)
    s1 = s2 = 0
    n = len(x) // 28
    for i in range(n):
        b = x[28 * i:28 * i + 28]
        prev = np.concatenate([[s2, s1], b])
        tries = []
        for f, (a, c) in enumerate(FILTERS):
            e = b - (prev[1:-1] * a + prev[:-2] * c) / 64
            tries.append((np.abs(e).max(), f))
        tries.sort()
        best = None
        for peak, f in tries[:2]:
            a, c = FILTERS[f]
            shift = 12
            while shift and peak > 7 << (12 - shift):
                shift -= 1
            for sh in (shift, min(12, shift + 1)):
                p1, p2, err, code = s1, s2, 0, []
                unit = 1 << (12 - sh)
                for v in b.tolist():
                    guess = (p1 * a + p2 * c + 32) >> 6
                    q = (v - guess + (unit >> 1)) >> (12 - sh)
                    q = -8 if q < -8 else 7 if q > 7 else q
                    r = guess + q * unit
                    r = -32768 if r < -32768 else 32767 if r > 32767 else r
                    err += (r - v) * (r - v)
                    code.append(q & 15)
                    p1, p2 = r, p1
                if best is None or err < best[0]:
                    best = err, f, sh, code, p1, p2
        _, f, sh, code, s1, s2 = best
        flag = 0 if loop is None else 2
        if loop is not None and i == loop // 28: flag |= 4
        if i == n - 1: flag |= 1
        out += bytes([f << 4 | sh, flag]) + bytes(code[k] | code[k + 1] << 4 for k in range(0, 28, 2))
    if loop is None:
        out += bytes([0, 7]) + bytes([0x77] * 14)
    return bytes(out)

# ---- envelopes ----------------------------------------------------------------------

DB = 20 / math.log(10)

def fall(speed):
    """dB per second -> shift of an exponential decrease with step 8"""
    if speed <= 0:
        return 31
    return min(30, max(0, round(11 - math.log2(speed / (DB * 44100 * 8 / 32768)))))

def adsr(z):
    shift = 0
    if z["attack"] > 0:                              # straight up: 32768 in this many milliseconds
        shift = min(20, max(0, round(11 + math.log2(z["attack"] * 44.1 * 7 / 32768))))
    level = 15
    if z["decay"] and z["to"]:
        level = max(0, min(15, round(16 * 10 ** (-z["to"] / 20)) - 1))
    one = shift << 10 | min(15, fall(z["decay"]) if level < 15 else 0) << 4 | level
    if z["sustain"]:
        want = z["sustain"] / (DB * 44100 / 32768)   # try all steps
        s, step = min(((s, st) for s in range(31) for st in range(4)),
                      key=lambda q: abs(math.log2((8 - q[1]) * 2.0 ** (11 - q[0]) / want)))
        two = 0xC000 | s << 8 | step << 6
    else:
        two = 0x4000 | 31 << 8                       # stays
    return one, two | 0x20 | fall(z["release"])

# ---- the bank -------------------------------------------------------------------------

def loud(db):
    """The library squares the volume, so half the number is 12 dB less"""
    return max(1, min(127, round(127 * 10 ** (db / 40))))

ROOM = 480 * 1024                                    # sound memory, less what the echo needs

# The original's effect program is an echo: what is sent to it comes back on the left after 180 ms
# and on the right after 255 ms, and a quarter of both goes around again. It also adds some of what
# it gets to the direct sound. Every voice has its own level for it, in steps of 6 dB. A PlayStation
# voice can only be sent or not, so the level is one for the whole stage, the one that fits its music
# best, and voices that are closer to nothing than to that are not sent.
QUIETER = 2.5                                        # dB. SOUND.C plays everything that much louder

def echo_program(d):
    """-> level in, level back in, levels of the left and the right echo, of the direct sound, delays in samples"""
    w = struct.unpack(">%dH" % (len(d) // 2), d)
    c = [(v ^ 0x8000) / 32768 - 1 for v in w[32:96]]
    return c[5], c[9], c[10] * c[12], c[10] * c[13], c[5] * c[11] * c[12], w[97], w[98]

def sends(info, tones, songs, direct):
    """gives every zone its level for the echo in dB (None = nothing), and returns the stage's level"""
    for name, v in info.items():
        b, n = map(int, name.split(","))
        layers = tones[b][n]["layers"] if n < len(tones.get(b, [])) else []
        for i, z in enumerate(v["zones"]):
            lay = layers[-1] if v["fm"] else layers[i]
            to, level = lay["r"][10] & 7, lay["level"]
            z["send"] = 6.0 * (to - level) if to and level else None
            z["more"] = 20 * math.log10(1 + direct * 10 ** (z["send"] / 20)) if z["send"] is not None else 0
    heard = []                                       # how loud and how much of it goes to the echo, for each note
    for s in songs:
        now = {}
        for e in s[2]:
            if e[3] == "program": now[e[4]] = e[5], e[6]
            if e[3] != "on" or e[4] not in now: continue
            for z in info.get("%d,%d" % now[e[4]], {}).get("zones", ()):
                if z["low"] <= e[5] <= z["high"] and z["send"] is not None:
                    heard.append((10 ** (z["db"] / 20) * e[6] / 127, 10 ** (z["send"] / 20)))
    best = 0.0
    for g in range(1, 101):                          # leaves out as little as possible
        off = sum(a * min(abs(q - g / 100), q) for a, q in heard)
        if g == 1 or off < least:
            best, least = g / 100, off
    for v in info.values():
        for z in v["zones"]:
            z["echo"] = z["send"] is not None and 10 ** (z["send"] / 20) > best / 2
    return best

def lost(x):
    """how much of a sound is gone with half of its samples, 0 to 1"""
    f = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    return f[len(f) // 2:].sum() / max(f.sum(), 1e-9)

# ---- who plays what ---------------------------------------------------------------------
#
# LibSnd does not look at channels. When a key is let go, it stops every voice of the same tune that
# has this key of this instrument, and a pitch bend, a volume or a side goes to all voices of the
# instrument. The original's effects often play one instrument on two to five channels, a little apart
# in time and pitch. So here such channels must not meet:
#   - a channel whose bend, volume or side moves while it plays gets a copy of the instrument (a program)
#   - the others share one, but each has keys of its own in it. A bend that never changes is put into
#     the pitch of those keys

class Program:
    def __init__(self, voice):
        self.voice = voice                           # tone bank, number
        self.plain = set()                           # keys that are played as they are
        self.blocks = {}                             # (number of the channel, bend) -> [keys, distance to their new place]

    def place(self, info):
        """finds the new places. -> False if there is no room"""
        taken = set(range(min(self.plain), max(self.plain) + 1)) if self.plain else set()
        top = max([math.ceil(z["key"]) for z in info["zones"]] + [0])
        for block in self.blocks.values():
            low, high = min(block[0]), max(block[0])
            for d in sorted(range(-low, 128 - high), key=abs):
                if d and top + d <= 124 and not taken & set(range(low + d, high + d + 1)):
                    break
            else:
                return False
            block[1] = d
            taken |= set(range(low + d, high + d + 1))
        return len(self.tones(info)) <= 16

    def tones(self, info):
        """-> [(zone, lowest key, highest key, distance, bend)]"""
        out = []
        for keys, d, bend in [(self.plain, 0, 64)] + [(k, d, b) for (_, b), (k, d) in self.blocks.items()]:
            for z in info["zones"] if keys else ():
                here = [k for k in keys if z["low"] <= k <= z["high"]]
                if not here: continue
                last = lambda n: math.floor(z["key"] + 23 + 12 * n)      # two octaves up is all the PlayStation can do
                low, n = min(here), 0
                while low <= max(here):              # above that with half of the samples, but only there
                    high = min(last(n), max(here))
                    if any(low <= k <= high for k in here):
                        out.append((z, low + d, high + d, d, bend, n))
                    low, n = max(low, high + 1), n + 1
        return out

def share(tunes, info):
    """-> programs, and for each tune {(channel, voice): (program, block or None)}"""
    programs, routes = [], []
    copies = {}
    def copy(voice, n):
        have = copies.setdefault(voice, [])
        while len(have) <= n:
            have.append(Program(voice))
            programs.append(have[-1])
        return have[n]
    for tune in tunes:
        now, users, began, moves, bend = {}, {}, {}, set(), {}
        for t, _, _, what, ch, a, b in tune[2]:
            if what == "program": now[ch] = a, b
            elif what == "on" and info.get("%d,%d" % now.get(ch, (-1, 0)), {}).get("zones"):
                users.setdefault(now[ch], {}).setdefault(ch, set()).add(a)
                began.setdefault(ch, t)
            elif ch in began and (what == "bend" or what == "control" and a in (7, 10)): moves.add(ch)
            elif what == "bend": bend[ch] = a
        route = {}
        for voice, channels in users.items():
            moving = [ch for ch in sorted(channels) if ch in moves] if len(channels) > 1 else []
            for n, ch in enumerate(moving):
                p = copy(voice, n)
                p.plain |= channels[ch]
                route[ch, voice] = p, None
            steady = [ch for ch in sorted(channels) if ch not in moving]
            for n, ch in enumerate(steady):
                at = len(moving)
                b = bend.get(ch, 64) if len(channels) > 1 else 64
                if n == 0 and b == 64:
                    p = copy(voice, at)
                    p.plain |= channels[ch]
                    route[ch, voice] = p, None
                    continue
                while True:
                    p = copy(voice, at)
                    old = p.blocks.get((n, b))
                    p.blocks[n, b] = [(old[0] if old else set()) | channels[ch], 0]
                    if p.place(info["%d,%d" % voice]): break
                    if old: p.blocks[n, b] = old     # no room: the next one
                    else: del p.blocks[n, b]
                    at += 1
                route[ch, voice] = p, (n, b)
        routes.append(route)
    for p in programs:                               # keys may have come in after the places were found
        if not p.place(info["%d,%d" % p.voice]):
            sys.exit("instrument %d,%d: no room for its keys" % p.voice)
    return programs, routes

def bank(folder, info, wanted):
    programs, tones, bodies, known = b"", b"", [], {}
    lists = [p.tones(info["%d,%d" % p.voice]) for p in wanted]
    for p, zs in zip(wanted, lists):
        for z, _, _, _, _, less in zs:
            path = os.path.join(folder, "BANK%d" % p.voice[0], z["file"])
            if (path, less) not in known:
                x, rate, key, loop = read_wav(path)
                key += 12 * math.log2(44100 / rate)
                for _ in range(less):
                    x = stretch(x, len(x) // 2)
                    loop = None if loop is None else loop // 2
                    key += 12
                bodies.append([x, loop])
                known[path, less] = [len(bodies), key]
    # too much? Then the sounds that lose the least get half as many samples
    order = sorted((lost(x), n) for n, (x, _) in enumerate(bodies) if len(x) > 4000)
    halved = 0
    while sum(len(x) for x, _ in bodies) * 4 // 7 > ROOM and order:
        _, n = order.pop(0)
        x, loop = bodies[n]
        bodies[n] = [stretch(x, len(x) // 2), None if loop is None else loop // 2]
        next(k for k in known.values() if k[0] == n + 1)[1] += 12
        halved += 1
    if halved:
        print("   %d of %d samples at half the rate, to fit:" % (halved, len(bodies)))
    for k in known.values():
        x, k[1], loop = fit(bodies[k[0] - 1][0], k[1], bodies[k[0] - 1][1])
        bodies[k[0] - 1] = encode(x, loop)
    for i, (p, zs) in enumerate(zip(wanted, lists)):
        v = info["%d,%d" % p.voice]
        programs += struct.pack("<BBBBBbhII", len(zs), 127, 0, 0, 64, 0, 0, 0, 0)
        for z, low, high, distance, bend, less in zs:
            vag, key = known[os.path.join(folder, "BANK%d" % p.voice[0], z["file"]), less]
            key += distance - (bend - 64) / 64 * v["bend"]
            centre = math.ceil(key)
            shift = min(127, round((centre - key) * 128))
            one, two = adsr(z)
            side = z["pan"]
            pan = 64 if not side & 15 else 64 + (1 if side & 16 else -1) * round(63 * (1 - 10 ** (-(side & 15) * 3 / 20)))
            tones += struct.pack("<16B2H2h4H", 0, 4 if z["echo"] else 0, loud(z["db"] + z["more"] - QUIETER), pan, centre, shift, low, high,
                                 0, 0, 0, 0, v["bend"], v["bend"], 0xB1, 0xB2, one, two, i, vag, 0xC0, 0xC1, 0xC2, 0xC3)
        tones += bytes(32 * (16 - len(zs)))
    vb = b"".join(bodies)
    n = len(wanted)
    size = 32 + 128 * 16 + n * 512 + 512 + len(vb)
    count = sum(len(zs) for zs in lists)
    vh = struct.pack("<4sIIIHHHHBBBBI", b"pBAV", 7, 0, size, 0xEEEE, n, count, len(bodies), 127, 64, 0, 0, 0xFFFFFFFF)
    vh += programs + struct.pack("<BBBBBbhII", 0, 127, 0, 0, 64, 0, 0, 0, 0) * (128 - n) + tones
    vh += struct.pack("<256H", *([0] + [len(b) // 8 for b in bodies] + [0] * 256)[:256])
    return vh, vb

def seq_file(seq, programs, route):
    beat, tempo, events, loops, end = seq
    tempo = es.tempo_map(tempo)
    raw = [(t, -1, b"\xFF\x51" + struct.pack(">I", us)[1:]) for t, us in tempo[1:]]
    if len(loops) > 1:                               # controller 99: 20 = the loop begins, 30 = it ends. 6 = how often
        raw.append((loops[0], -1, b"\xB0\x63\x14"))
        raw.append((loops[0], -1, b"\xB0\x06\x7F"))
        raw.append((loops[1], 3, b"\xB0\x63\x1E"))
    together = [voice for _, voice in route]
    together = {ch for ch, voice in route if together.count(voice) > 1}
    now, began, bend = {}, set(), {}
    for t, order, _, what, ch, a, b in events:
        if ch in together and ch not in began and what != "on":
            t = 0                                    # set before anybody plays: it would change the others too
        p, block = route.get((ch, now.get(ch)), (None, None))
        distance = p.blocks[block][1] if block else 0
        if what == "program":
            now[ch] = a, b
            p, block = route.get((ch, now[ch]), (None, None))
            if p: raw.append((t, order, bytes([0xC0 | ch, programs.index(p)])))
        elif what == "control":
            if a in (7, 10): raw.append((t, order, bytes([0xB0 | ch, a, b])))     # the library has no vibrato
        elif what == "bend":
            bend[ch] = a
            if ch in began and not block: raw.append((t, order, bytes([0xE0 | ch, 0, a])))
        elif p:                                      # not for an empty instrument: the library would take number 0
            raw.append((t, order, bytes([0x90 | ch, a + distance, b])))           # velocity 0 = let go
            if what == "on":
                began.add(ch)                        # the library begins every note without a bend
                if bend.get(ch, 64) != 64 and not block: raw.append((t, order, bytes([0xE0 | ch, 0, bend[ch]])))
    raw.sort(key=lambda e: e[:2])
    out, last = struct.pack(">4sIH", b"pQES", 1, beat) + struct.pack(">I", tempo[0][1])[1:] + b"\x04\x02", 0
    for t, _, b in raw:
        out += es.varlen(t - last) + b
        last = t
    return out + es.varlen(max(0, end - last)) + b"\xFF\x2F\x00"

SOUNDS = 0x0600EF74, 0x0600F0F4                      # in A.BIN: which sequence each sound is. 0x100 and up, 0x200 and up
NUM_SOUNDS = 0x28, 0x38

STAGES = "7_1 7_2 2_1 2_2 2_3 3_1 3_2 4_1 4_2 5_1 5_2 6_1 6_2 1_1 1_2 8_1 8_2 9_1 9_2 MENU".split()

BOSS_TUNE = {"2_1": "2_3"}                         # stages where another stage's music begins near the end

def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    for stage in sys.argv[4:] or STAGES:
        convert(*sys.argv[1:4], stage)

def convert(src, conv, out, stage):
    menu = stage == "MENU"
    name = "KAZUMA" if stage == "9_2" else "STAGE" + ("7" if menu else stage[0])
    with open(os.path.join(src, "files", "A.BIN"), "rb") as f:
        program_file = f.read()
    parts = es.load(os.path.join(src, "files", name + ".SND"))
    folder = os.path.join(conv, "sound", name)
    with open(os.path.join(folder, "SOUND.JSON")) as f:
        info = json.load(f)
    tones = {b: es.read_tones(d) for (t, b), d in parts.items() if t == 0}
    def get(b, i):
        d = parts[1, b]
        return es.finish_sequence(es.read_sequence(d, es.sequences(d)[i]), tones, b)

    music = None if menu else get(2, 3 if stage == "9_2" else 2 + int(stage[2]))
    boss = get(2, 2 + int(BOSS_TUNE[stage][2])) if stage in BOSS_TUNE else None      # begins in the middle of the stage
    extra = {"DEAD": get(2, 2), "CLEAR": get(2, 1)}
    if menu: extra["START"] = get(2, 0)
    effects = {}
    for k in (0,) if menu else (0, 1):
        for i in range(NUM_SOUNDS[k]):
            b, n = struct.unpack_from(">HH", program_file, SOUNDS[k] - 0x06004000 + 8 * i)
            if n < len(es.sequences(parts[1, b])):
                s = get(b, n)
                if max([e[6] for e in s[2] if e[3] == "on"] + [0]) > 2:      # some are only there to fill the list
                    effects[64 * k + i] = s
    for name, v in info.items():                     # at which key each sample sounds as it is
        for z in v["zones"]:
            _, rate, key, _ = read_wav(os.path.join(folder, "BANK" + name.split(",")[0], z["file"]))
            z["key"] = key + 12 * math.log2(44100 / rate)
    tunes = ([music] if music else []) + ([boss] if boss else []) + list(extra.values()) + list(effects.values())
    programs, routes = share(tunes, info)
    route = {id(tune): r for tune, r in zip(tunes, routes)}
    make = lambda tune: seq_file(tune, programs, route[id(tune)])
    into, again, left, right, direct, first, second = echo_program(parts[2, 0])
    level = sends(info, tones, [s for s in (music, boss) if s] or list(extra.values()), direct)
    vh, vb = bank(folder, info, programs)
    base = os.path.join(out, "MENU" if menu else "ST" + stage.replace("_", ""))
    seq = make(music) if music else b""
    os.makedirs(out, exist_ok=True)
    def write(ext, d):
        with open(base + ext, "wb") as f:
            f.write(d + bytes(-len(d) % 2048))
    write(".VH", vh)
    write(".VB", vb)
    if music: write(".SEQ", seq)
    if boss: write("B.SEQ", make(boss))
    effects[62], effects[63] = extra["DEAD"], extra["CLEAR"]     # two short tunes, as sounds 0x13E and 0x13F
    if menu: effects[61] = extra["START"]            # one more for the sound test: 0x13D
    table, body = [0] * 128, b""
    for i, s in sorted(effects.items()):
        table[i] = 512 + len(body)
        body += make(s)
        body += bytes(-len(body) % 4)
    q = lambda v: max(0, min(0x7FFF, round(v * 32768)))
    # one half of the echo's memory has the left side, the other half the right side, at 22050 Hz
    table[120:125] = q(left * level) | q(right * level) << 16, round(first / 8) | round(second / 8) << 16, q(into), q(again * 2), q(.85)
    write(".SFX", struct.pack("<128I", *table) + body)
    print("stage %s: echo at %.0f dB, %d ms and %d ms" % (stage, 20 * math.log10(level), first / 44.1, second / 44.1))
    print("stage %s: %d instruments, %d KB of samples, music %d KB, %d effects %d KB" % (
        stage, len(programs), len(vb) // 1024, len(seq) // 1024, len(effects) - len(extra), len(body) // 1024))

if __name__ == "__main__":
    main()
