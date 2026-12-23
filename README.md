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

**Status:** G1, the core (oogs issue 3): `gs_init` and the caps, the display (modes, front and back buffers and the
flip, palettes and fades, the two layers), surfaces locked through the aperture, rectangles moved through it, input
(a state area and events) and the frame clock, on today's OODOS 2 (2.12 or later) and the OO-2's card. Not yet: draw
lists, sprites, tiles and text (G2, oogs issue 4), DMA transfers (G3), sound (G4), the games' renderers (G5, G6) and
assets (G7). The design is the oocs wiki page "OOGS design" (oogs issue 1), with the owner's decisions marked in it;
the work is on the OOCS project board on Gitea.

Building and using it
---------------------

GS needs OOCC 1.11.0 or later (`cl65 -t oodos`, the LARGE model OODOS's programs use).

```
make OODOS=<an oodos checkout>      # build/oogs.lib; oocc 1.11.0 built once and cached if OOCC isn't given
cl65 -t oodos -O -I include -o GAME.816 game.c build/oogs.lib
```

A program includes `<gs.h>` alone. The frame loop:

```c
struct gs_caps caps = { sizeof caps };
struct gsi_state in = { sizeof in };

gs_init(GS_VERSION, &caps);
gsd_mode(640, 480);
gsd_buffers(2, 0, 0, GS_I8);               /* front and back */
while (!quit) {
    gsi_poll(&in);                          /* the keys held, the mouse */
    update_game(&in);
    draw_world(gsd_back());                 /* gss_lock it, draw, or gst_upload from memory */
    gsd_flip();                             /* at the vertical blank */
}
gs_shutdown();
```

[docs/reference.md](docs/reference.md) is the programmer's reference: every call, its records and errors, and what
today's OODOS sets the limits of (the flip waits for the blank in the call until OODOS has vertical blank events; the
input area is GS's own, up to date at each poll). The tests run on the emulated OO-2 under OODOS
([test/README.md](test/README.md)); [CHANGELOG.md](CHANGELOG.md) says what each step added.

Licence and trademarks
----------------------

MIT ([LICENSE](LICENSE)); [THIRD-PARTY.md](THIRD-PARTY.md) lists what was taken from others (nothing). The One Off
names and logos (OOGS and the rest) are trademarks of One Off Endeavors, LLC, not under the licence:
[TRADEMARKS.md](TRADEMARKS.md).
