OOGS, One Off Graphics & Sound
==============================

OOGS ("GS") is the OO-2's shared library for games and multimedia programs. It covers four things behind one API:

- graphics;
- sound;
- input;
- timing.

At startup it reads what the cards can do (their caps) and picks a hardware path for each feature, or a software
path where the hardware has none, so one program runs on any card firmware, with or without an OO-AP. It is a static
library, linked into each program, and built so that a loadable form is cheap to add later. It is OOLIB's successor
on the OO-2.

**Where it sits.** Programs link OOGS; OOGS calls OODOS 2, which drives the video card, the sound card, the USB card's
input and the OO-AP. Dependencies only point down: nothing below OOGS knows it exists, and OOGS never depends on what
is built on it. OOGUI, the graphical UI library (repository `oogui`), builds on OOGS, so a desktop app links OOGUI and
a game links OOGS alone. OOGS lives outside OODOS, which ships only OOUI, the text UI library.

OOGS is part of the One Off Computer System (OOCS): the repository `oocs` holds what crosses the repositories.

**Status:** design; no code yet. The design is the oocs wiki page "OOGS design", tracked by this repository's issue 1
(oogs#1), with the owner's decisions of 2026-12-21 (oocs#33) marked in it. It is built in steps, G1 to G7, one
pull request each; the work is on the OOCS project board on Gitea.

Licence and trademarks
----------------------

MIT ([LICENSE](LICENSE)); [THIRD-PARTY.md](THIRD-PARTY.md) lists what was taken from others (nothing yet). The One Off
names and logos (OOGS and the rest) are trademarks of One Off Endeavors, LLC, not under the licence:
[TRADEMARKS.md](TRADEMARKS.md).
