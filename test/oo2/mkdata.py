"""mkdata.py: the files G3's tests load (test_xfer.cpp, progs/gsx.c), into OUT: each byte i of each is PAT(i), as
gsx.c and test_xfer.cpp compute it.

    PAT64.I8    65,536 bytes: a 256 x 256 I8 surface
    PAT64B.I8   the same, a second file for the measurement (each read cold once)
    BIG.I8      307,200 bytes: a 640 x 480 I8 surface
    SHORT.I8    1,000 bytes

Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
"""
import os
import sys


def pat(n):
    return bytes((i + (i >> 8) * 3 + (i >> 16) * 7) & 0xFF for i in range(n))


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for name, n in (("PAT64.I8", 65536), ("PAT64B.I8", 65536), ("BIG.I8", 640 * 480), ("SHORT.I8", 1000)):
        with open(os.path.join(out, name), "wb") as f:
            f.write(pat(n))


if __name__ == "__main__":
    main()
