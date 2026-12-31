"""
cpe2exe.py - makes a PlayStation program (.EXE) out of the linker's .CPE file.

    python cpe2exe.py MAIN.CPE MAIN.EXE

It does the work of cpe2x.exe, which crashes when a program has more than 1028 pieces.
"""
import os
import struct
import sys

if len(sys.argv) != 3:
    sys.exit(__doc__)
cpe = open(sys.argv[1], "rb").read()
if cpe[:4] != b"CPE\x01":
    sys.exit("%s is not a CPE file" % sys.argv[1])

# the file is a row of small records. The first byte says what each one is
pieces, start = [], None
at = 4
while at < len(cpe) and cpe[at] != 0:                # 0 = the end
    kind = cpe[at]
    at += 1
    if kind == 1:                                    # a piece of the program: address, length, the bytes
        address, length = struct.unpack_from("<II", cpe, at)
        pieces.append((address, cpe[at + 8:at + 8 + length]))
        at += 8 + length
    elif kind == 3:                                  # a register: 0x90 is where the program begins
        register, value = struct.unpack_from("<HI", cpe, at)
        if register == 0x90:
            start = value
        at += 6
    elif kind == 8:                                  # which processor
        at += 1
    else:
        sys.exit("unknown record %d at %d" % (kind, at - 1))
if not pieces or start is None:
    sys.exit("%s has no program in it" % sys.argv[1])

# put the pieces in their places. The size must be whole CD sectors of 2048 bytes
low = min(address for address, _ in pieces)
high = max(address + len(data) for address, data in pieces)
program = bytearray((high - low + 2047) // 2048 * 2048)
for address, data in pieces:
    program[address - low:address - low + len(data)] = data

# the header, one sector as well
header = bytearray(2048)
header[0:8] = b"PS-X EXE"
struct.pack_into("<IIII", header, 0x10, start, 0, low, len(program))
struct.pack_into("<I", header, 0x30, 0x801FFFF0)     # the stack
text = b"Sony Computer Entertainment Inc. for Europe area"
header[0x4C:0x4C + len(text)] = text

with open(sys.argv[2], "wb") as f:
    f.write(header + program)
print("%s: %d pieces, %d bytes, begins at 0x%08x" % (os.path.basename(sys.argv[2]), len(pieces), len(header) + len(program), start))
