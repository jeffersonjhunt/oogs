#!/usr/bin/env python3
"""mkbad.py: BAD.MC for G5d's test of a refused overlay: a copy of an overlay (ooap's EXAMPLE.MC, the emulator's copy)
with one byte of its code changed, the byte in its middle, so the card's CRC no longer holds (reason 5, CRC).

    python3 -I test/oo2/mkbad.py IN.MC OUT.MC
"""

import sys


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__)
    b = bytearray(open(argv[0], "rb").read())
    if len(b) < 100:
        sys.exit("mkbad.py: %s is too short for an overlay" % argv[0])
    b[len(b) // 2] ^= 0x10
    open(argv[1], "wb").write(bytes(b))


if __name__ == "__main__":
    main(sys.argv[1:])
