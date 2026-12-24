"""mkbig.py: GSNBIG.SMP, GSN's sample of 144 KB for test_sound's load from a file (progs/gsn.c's "GSN big").

Byte i is a pattern each 4 KB piece differs in, then, for the last 16 KB, a square wave of 32 bytes, 8-bit signed:
the sample's loop, heard only if every byte came. test_sound.cpp computes the same (big()).

    python3 -I mkbig.py OUT
"""
import sys

BIG = 147456
LOOP = BIG - 16384


def byte(i):
    if i >= LOOP:
        return 0x40 if i & 16 else 0xC0
    return (i ^ (i >> 8) ^ (i >> 16)) & 0xFF


def main():
    with open(sys.argv[1], "wb") as f:
        f.write(bytes(byte(i) for i in range(BIG)))


if __name__ == "__main__":
    main()
