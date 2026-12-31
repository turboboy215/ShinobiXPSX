#!/usr/bin/env python3
"""Step 5 of the Shinobi-X PS1 port: music to MIDI, instruments and effects to WAV.

usage: python extract_sound.py <extracted folder> <converted folder> [STAGE1]

Writes, under <converted folder>/sound/<STAGEn>/:
  SEQb_nn.MID    every sequence. Bank 2 is the music, the others are sound effects
  BANKb/Vvv_Ll.WAV        the samples: tone bank b, voice (program) v, layer l
  BANKb/Vvv_FM_Knnn.WAV   voices the Saturn's sound chip made by FM, played at a few keys
  SOUND.JSON     how the voices are put together; make_ps1_sound.py reads it

A .SND file has a map of the sound memory, then LZSS blocks: sequence banks, tone banks and
a program for the effect processor (left out: the PlayStation has its own reverb).

The velocities in the MIDI files already went through the voices' velocity curves, because
the drums and the lead are written with velocities of 1 to 22 and would be silent without.
Loops are marked with the markers loopStart and loopEnd.
"""
import sys, os, glob, json, struct, math
import numpy as np
from lzss import unpack

u16 = lambda d, p: struct.unpack_from(">H", d, p)[0]
u32 = lambda d, p: struct.unpack_from(">I", d, p)[0]
RATE = 44100

def load(path):
    """-> {(type, bank): data}. type 0 = tones, 1 = sequences, 2 = effect program"""
    with open(path, "rb") as f:
        d = f.read()
    out, p = {}, 0x80
    while p < len(d) - 4:
        key = d[p], d[p + 1]
        out[key], p = unpack(d, p + 2)
    return out

# ---- sequences ------------------------------------------------------------------

def sequences(d):
    return [u32(d, 2 + 4 * i) for i in range(u16(d, 0))]

def read_sequence(d, p):
    """-> ticks per beat, [(ticks, microseconds per beat)], [(time, what, channel, a, b, c)], [loop start, loop end]"""
    beat, ntempo, first, _ = struct.unpack_from(">4H", d, p)
    tempo = [(u32(d, p + 8 + 8 * i), u32(d, p + 12 + 8 * i)) for i in range(ntempo)]
    q, t, more_gate, more_time, events, loops, back = p + first, 0, 0, 0, [], [], None
    while True:
        if back and back[1] == 0:                    # the end of a repeated part
            q, back = back[0], None
            continue
        c = d[q]
        if back and not 0x88 <= c <= 0x8F:           # 0x88 to 0x8F belong to the event after them and do not count
            back[1] -= 1
        event = None                                 # every event waits first: step = the time since the one before it
        if c < 0x80:                                 # note: key, velocity, length, time
            key, vel, gate, step = d[q + 1:q + 5]
            event = "note", c & 0x1F, key, vel, gate + ((c & 0x40) << 2) + more_gate
            step += (c & 0x20) << 3
            q += 5
            more_gate = 0
        elif c == 0x81:                              # play an earlier part again: where, how many events
            back = [q + 4, d[q + 3]]
            q = p + first + u16(d, q + 1)
            continue
        elif c == 0x82:
            step = d[q + 1]
            q += 2
        elif c == 0x83:
            return beat, tempo, events, loops, t
        elif 0x88 <= c <= 0x8B:
            more_gate += (0x200, 0x800, 0x1000, 0x2000)[c - 0x88]
            q += 1
            continue
        elif 0x8C <= c <= 0x8F:
            more_time += (0x100, 0x200, 0x800, 0x1000)[c - 0x8C]
            q += 1
            continue
        elif c >> 4 in (0xA, 0xB):
            if c >> 4 == 0xB:
                event = "control", c & 15, d[q + 1], d[q + 2], 0
            step = d[q + 3]
            q += 4
        elif c >> 4 in (0xC, 0xD, 0xE):
            if c >> 4 != 0xD:
                event = "program" if c >> 4 == 0xC else "bend", c & 15, d[q + 1], 0, 0
            step = d[q + 2]
            q += 3
        else:
            raise ValueError("unknown sequence command %02X" % c)
        t += step + more_time
        more_time = 0
        if event:
            events.append((t,) + event)
        elif c == 0x82:
            loops.append(t)

def curve(table, v):
    """a voice's velocity curve: straight lines between three points"""
    x0 = y0 = 0
    for i in range(3):
        x1, y1 = table[1 + 3 * i], table[2 + 3 * i]
        if v <= x1:
            return y1 if x1 == x0 else round(y0 + (y1 - y0) * (v - x0) / (x1 - x0))
        x0, y0 = x1, y1
    return y0

def finish_sequence(seq, banks, own):
    """Velocities through the curves, and separate note-ons and note-offs, in the right order"""
    beat, tempo, events, loops, end = seq
    if len(loops) > 1:
        end = loops[1]
    else:                                            # the last chord starts at the very end
        end = max([end] + [e[0] + max(e[5], 1) for e in events if e[1] == "note"])
    state, out, sounding = {}, [], {}
    for i, (t, what, ch, a, b, c) in enumerate(events):
        if t > end:
            continue
        s = state.setdefault(ch, {"bank": own, "program": 0})
        if what == "control" and a in (0, 32):
            if a == 32: s["bank"] = b
            continue
        if what == "program":
            s["program"] = a
            out.append((t, 1, i, "program", ch, s["bank"], a))
            continue
        if what != "note":
            out.append((t, 1, i, what, ch, a, b))
            continue
        if t >= end:                                 # already part of the next time around
            continue
        voice = banks.get(s["bank"], [])
        voice = voice[s["program"]] if s["program"] < len(voice) else None
        vel = max(1, curve(voice["curve"], b)) if voice else b
        old = sounding.get((ch, a))
        if old and old[2] == t:                      # written twice
            continue
        if old and old[0] > t:                       # the same key again before it was let go
            out[old[1]] = (t, 0) + out[old[1]][2:]
        off = min(t + max(c, 1), end)
        out.append((t, 2, i, "on", ch, a, vel))
        out.append((off, 0, i, "off", ch, a, 0))
        sounding[ch, a] = off, len(out) - 1, t
    out.sort(key=lambda e: e[:3])
    return beat, tempo, out, loops[:2], end

def varlen(n):
    b = bytes([n & 127])
    while n > 127:
        n >>= 7
        b = bytes([n & 127 | 128]) + b
    return b

def tempo_map(tempo):
    t, out = 0, []
    for ticks, us in tempo:
        if not out or out[-1][1] != us:
            out.append((t, us))
        t += ticks
    return out

def midi(seq, name, bend):
    """bend(bank, program) -> the voice's bend range in semitones"""
    beat, tempo, events, loops, end = seq
    raw = [(0, -1, b"\xFF\x03" + varlen(len(name)) + name.encode())]
    raw += [(t, -1, b"\xFF\x51\x03" + struct.pack(">I", us)[1:]) for t, us in tempo_map(tempo)]
    for t, text in zip(loops, (b"loopStart", b"loopEnd")):
        raw.append((t, 3 if text == b"loopEnd" else -1, b"\xFF\x06" + varlen(len(text)) + text))
    for t, order, _, what, ch, a, b in events:
        if what == "program":
            r = bend(a, b)
            raw.append((t, order, bytes([0xB0 | ch, 0, 0])))
            raw.append((t, order, bytes([0xB0 | ch, 32, a])))
            raw.append((t, order, bytes([0xC0 | ch, b])))
            for c, v in ((101, 0), (100, 0), (6, r), (38, 0)):
                raw.append((t, order, bytes([0xB0 | ch, c, v])))
        else:
            raw.append((t, order, {"on": bytes([0x90 | ch, a, b]), "off": bytes([0x80 | ch, a, 0]),
                                   "control": bytes([0xB0 | ch, a, b]), "bend": bytes([0xE0 | ch, 0, a])}[what]))
    raw.sort(key=lambda e: e[:2])
    track, last = b"", 0
    for t, _, b in raw:
        track += varlen(t - last) + b
        last = t
    track += varlen(max(0, end - last)) + b"\xFF\x2F\x00"
    return b"MThd" + struct.pack(">IHHH", 6, 0, 1, beat) + b"MTrk" + struct.pack(">I", len(track)) + track

# ---- voices ---------------------------------------------------------------------

def read_tones(d):
    """a tone bank -> voices. The sound chip's registers of each layer are kept in r"""
    mix, curves, peg, plfo = struct.unpack_from(">4H", d, 0)
    voices = []
    for i in range((mix - 8) // 2):
        p = u16(d, 8 + 2 * i)
        layers = []
        for k in range(d[p + 2] + 1 & 255):              # 0xFF = an empty voice
            b = d[p + 4 + 32 * k:p + 36 + 32 * k]
            layers.append(dict(low=b[0], high=b[1], r=struct.unpack(">11H", b[2:24]), level=b[24] >> 5, pan=b[24] & 31,
                               key=b[25], fine=(b[26] ^ 128) - 128, sources=(b[27], b[28]), curve=b[29]))
        n = (peg - curves) // 10
        c = layers[-1]["curve"] if layers else 0
        table = list(d[curves + 10 * (c if c < n else 0):][:10])
        voices.append(dict(bend=d[p] & 15, layers=layers, curve=table))
    return voices

def sample(d, lay):
    """-> 16-bit samples, loop start (or None)"""
    r = lay["r"]
    at, end = (r[0] & 15) << 16 | r[1], r[3]
    if r[0] >> 4 & 1:
        x = np.frombuffer(d[at:at + end], np.int8).astype(np.int16) << 8
    else:
        x = np.frombuffer(d[at:at + 2 * end], ">i2").astype(np.int16)
    return x, r[2] if r[0] >> 5 & 3 else None

# milliseconds for 96 dB, for the chip's 64 speeds
DECAY = [0, 0, 118200, 101300, 88600, 70900, 59100, 50700, 44300, 35500, 29600, 25300, 22200, 17700, 14800, 12700, 11100,
         8900, 7400, 6300, 5500, 4400, 3700, 3200, 2800, 2200, 1800, 1600, 1400, 1100, 920, 790, 690, 550, 460, 390, 340,
         270, 230, 200, 170, 140, 110, 98, 85, 68, 57, 49, 43, 34, 28, 25, 22, 18, 14, 12, 11, 8.5, 7.1, 6.1, 5.4, 4.3, 3.6, 3.1]
ATTACK = [0, 0, 8100, 6900, 6000, 4800, 4000, 3400, 3000, 2400, 2000, 1700, 1500, 1200, 1000, 860, 760, 600, 500, 430, 380,
          300, 250, 220, 190, 150, 130, 110, 95, 76, 63, 55, 47, 38, 31, 27, 24, 19, 15, 13, 12, 9.4, 7.9, 6.8, 6, 4.7, 3.8,
          3.4, 3, 2.4, 2, 1.8, 1.6, 1.3, 1.1, .93, .85, .65, .53, .44, .4, .35, 0, 0]

def envelope(lay):
    """attack in ms, first decay in dB per second down to a level in dB, second decay, release"""
    a, b = lay["r"][4], lay["r"][5]
    speed = lambda n: 96000 / DECAY[2 * n] if n else 0
    return dict(attack=ATTACK[2 * (a & 31)], decay=speed(a >> 6 & 31), to=(b >> 5 & 31) * 3.0,
                sustain=speed(a >> 11), release=speed(b & 31))

def is_fm(lay):
    return lay["r"][7] >> 12 >= 5

def loudness(lay):
    """in dB: 0 = the loudest"""
    return -(lay["r"][6] & 255) * 0.375 - (7 - lay["level"]) * 6 if lay["level"] else -200

VIBRATO_HZ = [.17, .19, .23, .27, .34, .39, .45, .55, .68, .78, .92, 1.1, 1.39, 1.6, 1.87, 2.27, 2.87, 3.31, 3.92, 4.79, 6.15,
              7.18, 8.6, 10.8, 14.4, 17.2, 21.5, 28.7, 43.1, 57.4, 86.1, 172.3]
VIBRATO_CENTS = [0, 7, 13.5, 27, 55, 112, 230, 494]

def render_fm(d, layers, key, seconds):
    """Layers change the phase of others, or of themselves, as in the Saturn's sound chip:
    phase + (the outputs of two layers added << level) / 65536"""
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    waves, steps, gains, starts, ends, depth = [], [], [], [], [], []
    for lay in layers:
        x, start = sample(d, lay)
        r = lay["r"]
        waves.append([int(v) for v in x])
        starts.append(start or 0)
        ends.append(len(x))
        lfo = r[9]
        cycle = (VIBRATO_HZ[lfo >> 10 & 31] * t) % 1
        shape = (1 - 2 * cycle, np.where(cycle < .5, 1, -1), 1 - 4 * np.abs((cycle + .25) % 1 - .5), 0 * t)[lfo >> 8 & 3]
        cents = (key - lay["key"] + lay["fine"] / 256) * 100 + shape * VIBRATO_CENTS[lfo >> 5 & 7]
        steps.append((2 ** (cents / 1200)).tolist())
        e = envelope(lay)
        db = -np.minimum(t * e["decay"], e["to"])
        g = 10 ** ((db - (r[6] & 255) * .375) / 20)
        if e["attack"]:
            g *= np.minimum(1, t * 1000 / e["attack"])
        gains.append(g.tolist())
        depth.append(2 ** (r[7] >> 12) / 65536)
    out, m = np.zeros(n), [[0.0, 0.0] for _ in layers]     # the last two outputs of each layer
    pos = [0.0] * len(layers)
    source = [[s if s < len(layers) else 0 for s in lay["sources"]] for lay in layers]
    is_mod = [is_fm(lay) for lay in layers]
    loud = [10 ** ((loudness(lay) + (lay["r"][6] & 255) * .375) / 20) for lay in layers]
    for i in range(n):
        for k in range(len(layers)):
            p = pos[k]
            if is_mod[k]:
                x, y = source[k]
                p += (m[x][0] + m[x][1] if x == y else m[x][1] + m[y][1]) * depth[k]
            a = math.floor(p)
            f = p - a
            size = ends[k] - starts[k]
            if a < 0 or a >= ends[k] - 1:             # around the loop
                a = starts[k] + (a - starts[k]) % size
            b = a + 1 if a + 1 < ends[k] else starts[k]
            w = waves[k]
            v = (w[a] + (w[b] - w[a]) * f) * gains[k][i]
            q = pos[k] + steps[k][i]
            pos[k] = q if q < ends[k] else q - size
            m[k] = [m[k][1], v]
            if loud[k] > 1e-6:
                out[i] += v * loud[k]
    return out

def half_rate(x):
    k = np.arange(-31, 32)
    h = np.sinc(k / 2 * .92) * np.hamming(63)
    return np.convolve(x, h / h.sum(), "same")[::2]

def wav(path, x, rate, key, loop):
    """key: the MIDI key, with a fraction, at which the sample sounds as it is"""
    whole = int(math.floor(key))
    smpl = struct.pack("<9I", 0, 0, 1000000000 // rate, whole, int((key - whole) * 2 ** 32) & 0xFFFFFFFF, 0, 0, loop is not None, 0)
    if loop is not None:
        smpl += struct.pack("<6I", 0, 0, loop, len(x) - 1, 0, 0)
    data = np.asarray(x, "<i2").tobytes()
    body = b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, 2 * rate, 2, 16)
    body += b"data" + struct.pack("<I", len(data)) + data + b"smpl" + struct.pack("<I", len(smpl)) + smpl
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", len(body)) + body)

def zones(keys, width=4):
    """groups of keys that share one FM rendering: [(low, high, centre)]"""
    out, group = [], []
    for k in sorted(keys):
        if group and k - group[0] > width:
            out.append(group)
            group = []
        group.append(k)
    if group:
        out.append(group)
    ends = [(g[0] + g[-1] + 1) // 2 for g in out]
    r = []
    for i, g in enumerate(out):
        r.append((0 if i == 0 else r[-1][1] + 1, 127 if i == len(out) - 1 else (g[-1] + out[i + 1][0]) // 2, ends[i]))
    return r

def convert(path, out):
    name = os.path.splitext(os.path.basename(path))[0]
    parts = load(path)
    folder = os.path.join(out, "sound", name)
    os.makedirs(folder, exist_ok=True)
    banks = {b: read_tones(d) for (t, b), d in parts.items() if t == 0}
    used, songs = {}, 0
    for (t, b), d in sorted(parts.items()):
        if t != 1:
            continue
        for i, p in enumerate(sequences(d)):
            seq = finish_sequence(read_sequence(d, p), banks, b)
            now = {}
            for e in seq[2]:
                if e[3] == "program": now[e[4]] = e[5], e[6]
                if e[3] == "on" and e[4] in now: used.setdefault(now[e[4]], set()).add(e[5])
            text = "Shinobi-X %s sequence %d-%d" % (name, b, i)
            with open(os.path.join(folder, "SEQ%d_%02d.MID" % (b, i)), "wb") as f:
                f.write(midi(seq, text, lambda bank, v: banks[bank][v]["bend"] if v < len(banks.get(bank, [])) else 2))
            songs += 1
    info, count = {}, 0
    for b, voices in sorted(banks.items()):
        d = parts[0, b]
        sub = os.path.join(folder, "BANK%d" % b)
        os.makedirs(sub, exist_ok=True)
        for v, voice in enumerate(voices):
            parts_out = []
            layers = voice["layers"]
            fm = any(is_fm(l) for l in layers)
            for k, lay in enumerate(layers):
                x, loop = sample(d, lay)
                fn = "V%02d_L%d.WAV" % (v, k)
                key = lay["key"] - lay["fine"] / 256
                wav(os.path.join(sub, fn), x, RATE, key, loop)
                count += 1
                if not fm:
                    parts_out.append(dict(file=fn, low=lay["low"], high=lay["high"], db=loudness(lay), pan=lay["pan"],
                                          reverb=lay["r"][10] & 7, **envelope(lay)))
            keys = used.get((b, v), ())
            if fm and keys:
                carrier = layers[-1]
                for low, high, centre in zones(keys):
                    x = half_rate(render_fm(d, layers, centre, 1.3))
                    # it settles after a third of a second. From there it goes around, one end faded into the other
                    size, fade = 28 * 500, 28 * 90
                    a = len(x) - size - 64
                    a -= a % 28
                    ramp = np.arange(fade) / fade
                    y = x[:a + size].copy()
                    y[a + size - fade:] = y[a + size - fade:] * (1 - ramp) + x[a - fade:a] * ramp
                    peak = np.abs(y).max()
                    y = np.round(y * 30000 / peak)
                    fn = "V%02d_FM_K%03d.WAV" % (v, centre)
                    wav(os.path.join(sub, fn), y, RATE // 2, centre, a)
                    count += 1
                    e = envelope(carrier)
                    parts_out.append(dict(file=fn, low=low, high=high, db=20 * math.log10(peak / 30000), pan=0,
                                          reverb=carrier["r"][10] & 7, **{**e, "attack": 0}))
            info["%d,%d" % (b, v)] = dict(bend=voice["bend"], fm=fm, keys=sorted(used.get((b, v), ())), zones=parts_out)
    with open(os.path.join(folder, "SOUND.JSON"), "w") as f:
        json.dump(info, f, indent=1)
    print("%-8s %d sequences, %d samples" % (name, songs, count))

def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    names = sys.argv[3:] or ["*"]
    for path in sorted(glob.glob(os.path.join(sys.argv[1], "files", names[0] + ".SND"))):
        convert(path, sys.argv[2])

if __name__ == "__main__":
    main()
