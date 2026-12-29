#!/usr/bin/env python3
"""mkold.py: a released OODOS card with OOGS's test programs added (oogs issue 31: gsj_ on an OODOS without threads).

    python3 -I test/oo2/mkold.py PIN CARD.IMG.GZ OOFS MKCARD OUT.IMG NAME=PATH ...

PIN is the card's pin (test/oo2/oodos-2.16-card.pin: its key on the assets site, the .img.gz's sha256, the image's
sha256 and its kit). CARD.IMG.GZ, fetched from there (tests.cmake, by its key), is checked against both sums and
unpacked; the files in its FAT root (BOOT.BIN, TERM.BIN, OOFS.BIN, SYSTEM.OOF) are read out of it; each NAME=PATH is
copied into SYSTEM.OOF's /System/Commands by oofs's command (OOFS), typed X816, as oodos's tools/mksyscard.py adds a
command; and the card is made again by oodos's tools/mkcard.py (MKCARD) from the same files, in the same order. The
card's kernel, terminal, file group and shell are the release's, unchanged. Dates are SOURCE_DATE_EPOCH's, or the
cards' fixed 2026-12-04 12:00:00 UTC.
"""

import gzip
import hashlib
import os
import struct
import subprocess
import sys
import tempfile

EPOCH = "1796385600"


def root_files(d):
    """The FAT16 root's files of a superfloppy (no partition table), as (8.3 name, bytes), in the root's order."""
    bps, spc, rsvd, nfat, roots = struct.unpack_from("<HBHBH", d, 11)
    fatsz = struct.unpack_from("<H", d, 22)[0]
    fat = rsvd * bps
    root = fat + nfat * fatsz * bps
    data = root + (roots * 32 + bps - 1) // bps * bps
    cs = spc * bps
    out = []
    for e in range(root, root + roots * 32, 32):
        n = d[e:e + 11]
        if n[0] == 0:
            break
        if n[0] == 0xE5 or d[e + 11] & 0x18:        # deleted, the volume's label, a folder
            continue
        size, c = struct.unpack_from("<I", d, e + 28)[0], struct.unpack_from("<H", d, e + 26)[0]
        b = bytearray()
        while len(b) < size and 2 <= c < 0xFFF0:
            b += d[data + (c - 2) * cs:data + (c - 1) * cs]
            c = struct.unpack_from("<H", d, fat + 2 * c)[0]
        if len(b) < size:
            sys.exit("mkold.py: %s ends short" % n.decode())
        base, ext = n[:8].decode().rstrip(), n[8:].decode().rstrip()
        out.append((base + ("." + ext if ext else ""), bytes(b[:size])))
    return out


def main(argv):
    if len(argv) < 5:
        sys.exit(__doc__)
    pin, gz, oofs, mkcard, outp = argv[:5]
    key, gsum, isum, _kit = open(pin).read().split()[:4]
    z = open(gz, "rb").read()
    if hashlib.sha256(z).hexdigest() != gsum:
        sys.exit("mkold.py: %s isn't %s's card (its sha256)" % (gz, key))
    d = gzip.decompress(z)
    if hashlib.sha256(d).hexdigest() != isum:
        sys.exit("mkold.py: %s's image isn't %s's (its sha256)" % (gz, key))
    env = dict(os.environ)
    env.setdefault("SOURCE_DATE_EPOCH", EPOCH)
    with tempfile.TemporaryDirectory() as t:
        files = []
        for name, b in root_files(d):
            p = os.path.join(t, name)
            with open(p, "wb") as f:
                f.write(b)
            files.append("%s=%s" % (name, p))
        sysoof = os.path.join(t, "SYSTEM.OOF")
        if not os.path.exists(sysoof):
            sys.exit("mkold.py: no SYSTEM.OOF on the card")
        for a in argv[5:]:
            name, path = a.split("=", 1)
            subprocess.run([oofs, sysoof, "cp", path, ":System/Commands/" + name], check=True, env=env)
            subprocess.run([oofs, sysoof, "settype", "System/Commands/" + name, "X816"], check=True, env=env)
        subprocess.run([sys.executable, "-I", mkcard, outp] + files, check=True, env=env)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
