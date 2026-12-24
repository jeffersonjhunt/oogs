"""mkbig.py: the files test_sound reads from SYSTEM.OOF (progs/gsn.c):

    python3 -I mkbig.py big OUT      GSNBIG.SMP, a sample of 144 KB for "GSN big"
    python3 -I mkbig.py stream OUT   GSNSTRM.RAW, a stream's 22 KB for "GSN fstream"

GSNBIG.SMP's byte i is a pattern each 4 KB piece differs in, then, for the last 16 KB, a square wave of 32 bytes,
8-bit signed: the sample's loop, heard only if every byte came. GSNSTRM.RAW is 16-bit mono PCM, little-endian, in
chunks of 4 KB, chunk k's every sample 1000 x (k + 1), five chunks and a half: its last chunk is short. test_sound.cpp
computes the same (big(), and its stream's frames).
"""
import sys

BIG = 147456
LOOP = BIG - 16384
STRM = 22528
CHUNK = 4096


def big(i):
    if i >= LOOP:
        return 0x40 if i & 16 else 0xC0
    return (i ^ (i >> 8) ^ (i >> 16)) & 0xFF


def stream():
    out = bytearray()
    for i in range(0, STRM, 2):
        out += (1000 * (i // CHUNK + 1)).to_bytes(2, "little")
    return bytes(out)


def main():
    what, path = sys.argv[1], sys.argv[2]
    data = bytes(big(i) for i in range(BIG)) if what == "big" else stream()
    with open(path, "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
