#!/usr/bin/env python3
"""Step 1 of the Shinobi-X PS1 port: unpack the player's own European Saturn disc.

usage: python extract_disc.py <disc.img> <output folder>

Input is a raw 2352-byte-per-sector image: a CloneCD .img, ideally with its
.ccd beside it. Without a .ccd, the EU disc's known track starts are used.

Writes:  files/       every file in the ISO9660 filesystem
         cdda/        audio tracks as 44.1kHz stereo WAV
         IP.BIN       Saturn boot header (first 16 sectors)
         manifest.csv path, LBA, size, sector modes, sha1 (written last)
"""
import sys, os, re, csv, struct, wave, hashlib

RAW = 2352
CHUNK = 512                                      # sectors per read (~1.2 MB)
EU_PRODUCT = b"MK-81082"
EU_TRACKS = [(1, 4, 0), (2, 0, 191606), (3, 0, 202979)]


def payload(sec):
    """User data and a mode label for one raw sector."""
    if sec[15] == 1:
        return sec[16:16 + 2048], "M1"
    if sec[18] & 0x20:                           # Mode 2 Form 2 (streamed data)
        return sec[24:24 + 2324], "M2F2"
    return sec[24:24 + 2048], "M2F1"


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    img, out = sys.argv[1], sys.argv[2]
    total = os.path.getsize(img) // RAW
    f = open(img, "rb", buffering=0)

    def sectors(lba, count):
        while count:
            n = min(count, CHUNK)
            f.seek(lba * RAW)
            buf = f.read(n * RAW)
            if len(buf) != n * RAW:
                sys.exit("Image is truncated near sector %d" % lba)
            for i in range(n):
                yield buf[i * RAW:(i + 1) * RAW]
            lba += n
            count -= n

    ip = b"".join(payload(s)[0] for s in sectors(0, 16))
    if not ip.startswith(b"SEGA SEGASATURN"):
        sys.exit("Not a raw (2352-byte sector) Saturn disc image.")
    print("Product", ip[32:42].decode("ascii", "replace").strip(),
          "version", ip[42:48].decode("ascii", "replace").strip(),
          "date", ip[48:56].decode("ascii", "replace"))
    if EU_PRODUCT not in ip[32:42]:
        sys.exit("This is not the European release (%s)." % EU_PRODUCT.decode())

    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "IP.BIN"), "wb") as o:
        o.write(ip)
    rows = []

    starts = EU_TRACKS
    ccd = os.path.splitext(img)[0] + ".ccd"
    if os.path.exists(ccd):
        with open(ccd) as c:
            ents = re.findall(r"Point=0x(\w\w).*?Control=0x(\w\w).*?PLBA=(-?\d+)", c.read(), re.S)
        starts = sorted((int(p, 16), int(c, 16), int(l)) for p, c, l in ents if int(p, 16) < 100)
    audio_lbas = {l: t for t, c, l in starts if not c & 4}

    def extract(lba, size, rel):
        if lba in audio_lbas:                    # TITLE.PCM / ENDING.PCM are CD audio
            note = "CDDA:TRACK%02d" % audio_lbas[lba]
            rows.append((rel, lba, size, note, ""))
            print("%10s  %s (saved as cdda WAV)" % ("-", rel), flush=True)
            return
        path = os.path.join(out, "files", *rel.split("/"))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        modes, h, left = {}, hashlib.sha1(), size
        with open(path, "wb", buffering=1 << 20) as o:
            for s in sectors(lba, (size + 2047) // 2048):
                d, m = payload(s)
                modes[m] = modes.get(m, 0) + 1
                if m != "M2F2":
                    d = d[:min(left, 2048)]
                left -= 2048
                o.write(d)
                h.update(d)
        label = " ".join("%s:%d" % x for x in sorted(modes.items()))
        rows.append((rel, lba, size, label, h.hexdigest()))
        print("%10d  %s" % (size, rel), flush=True)

    def walk(lba, size, rel):
        data = b"".join(payload(s)[0] for s in sectors(lba, (size + 2047) // 2048))
        pos = 0
        while pos < size:
            n = data[pos]
            if n == 0:                           # records never cross a sector
                pos = (pos // 2048 + 1) * 2048
                continue
            r = data[pos:pos + n]
            pos += n
            ext, = struct.unpack("<I", r[2:6])
            ln, = struct.unpack("<I", r[10:14])
            raw_name = r[33:33 + r[32]]
            if raw_name in (b"\0", b"\1"):       # "." and ".."
                continue
            name = raw_name.decode("ascii", "replace").split(";")[0]
            if not re.fullmatch(r"[A-Za-z0-9_.\-]+", name) or name in (".", ".."):
                sys.exit("Unexpected file name on disc: %r" % name)
            if r[25] & 2:
                walk(ext, ln, rel + name + "/")
            else:
                extract(ext, ln, rel + name)

    pvd = payload(next(sectors(16, 1)))[0]
    if pvd[1:6] != b"CD001":
        sys.exit("No ISO9660 filesystem found.")
    walk(struct.unpack("<I", pvd[158:162])[0], struct.unpack("<I", pvd[166:170])[0], "")

    os.makedirs(os.path.join(out, "cdda"), exist_ok=True)
    for i, (trk, ctl, lba) in enumerate(starts):
        if ctl & 4:                              # data track
            continue
        end = starts[i + 1][2] if i + 1 < len(starts) else total
        with wave.open(os.path.join(out, "cdda", "TRACK%02d.WAV" % trk), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(44100)
            f.seek(lba * RAW)
            left = (end - lba) * RAW
            while left > 0:
                b = f.read(min(left, CHUNK * RAW))
                if not b:
                    sys.exit("Image is truncated in track %d" % trk)
                w.writeframesraw(b)
                left -= len(b)
        print("track %02d: %.1f s" % (trk, (end - lba) / 75), flush=True)

    rows.sort(key=lambda r: r[1])
    with open(os.path.join(out, "manifest.csv"), "w", newline="") as o:
        w = csv.writer(o)
        w.writerow(("path", "lba", "size", "sector_modes", "sha1"))
        w.writerows(rows)
    print("DONE: %d files, %d bytes" % (len(rows), sum(r[2] for r in rows)))


main()
