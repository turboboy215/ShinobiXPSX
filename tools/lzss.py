"""Shinobi-X LZSS (routine at 0x06004EE8 in A.BIN). All values are big-endian.

u32 header   bit 31 set, low 31 bits = output size in 16-bit words, minus 1
then groups  u16 flags, read from bit 15 down, one bit per item:
             1 = literal word
             0 = u16 copy: distance = value >> 4 words back, length = (value & 15) + 3
"""
import struct

def unpack(d, p=0):
    """Return (data, position just after the packed block)."""
    hdr, = struct.unpack_from(">I", d, p)
    if not hdr >> 31:
        raise ValueError("no LZSS header at 0x%X" % p)
    n = (hdr & 0x7FFFFFFF) + 1
    p += 4
    o = [0] * 4096                               # the window starts out as zeros
    end = 4096 + n
    while len(o) < end:
        flags, = struct.unpack_from(">H", d, p)
        p += 2
        for bit in range(15, -1, -1):
            if len(o) >= end:
                break
            w, = struct.unpack_from(">H", d, p)
            p += 2
            if flags >> bit & 1:
                o.append(w)
            else:
                s = len(o) - (w >> 4)
                for i in range((w & 15) + 3):
                    o.append(o[s + i])
    return struct.pack(">%dH" % n, *o[4096:end]), p
