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
flip, palettes and fades, the two layers), surfaces locked through the aperture, rectangles moved through it, input (a
state area and events) and the frame clock, on today's OODOS 2 (2.12 or later) and the OO-2's card; G2, drawing (oogs
issue 4): draw lists of fills, copies, blits, lines and text, sprites with banks and animation, tile layers with a
scrolled world, and fonts; G3, DMA transfers (oogs issue 7): rectangles to and from the program's memory by DMA where
OODOS has it (2.14), and surfaces loaded straight from files by DMA; G4, sound (oogs issue 8): effects with volume, pan
and pitch, music (MOD, `.sid` tunes, note blocks) and streams fed as the card asks, loaded by DMA from memory or from a
file; G5a, scaled columns (oogs issue 14): a whole frame's list of posts drawn in one call, in software, into a surface
or a frame in memory, for any ray-cast, 2.5D or sprite-scaling game; G5b, runs (oogs issue 15): parts of posts, each
placed at its own row, for sprites, overlays and anything see-through; jobs (oogs issue 23): a frame's work split
across the dual-816 card's two CPUs by a few calls (`gsj_`, on OODOS 2.17's threads), the same calls run in turn on
one CPU, and `gsr_cols_at` for drawing a view in parts; the OO-AP's jobs (oogs issue 17, G5d): the card opened
beside the program's own arithmetic, an overlay from the program's bundle, job records from named fields, and batches
sent and waited for as `gsj_`'s are (`gsa_`, on OODOS 2.18 and oocc's `<ooap.h>`); fixed point (oogs issue 37):
16.16 multiply and divide (`gsf_`), and `build/oogs-muldiv.lib` beside `build/oogs.lib`. Not yet: the card's path for
columns (G5c), DOOM's columns and spans (G6), and assets (G7). The design is the oocs wiki page "OOGS design" (oogs issue 1), with the owner's decisions marked in it;
the work is on the OOCS project board on Gitea.

Building and using it
---------------------

GS needs OOCC 1.17.0 or later (`cl65 -t oodos`, the LARGE model OODOS's programs use; its C11 threads for jobs, and
`<ooap.h>`'s OO-AP jobs for `gsa_`).

```
make OODOS=<an oodos checkout>      # build/oogs.lib and build/oogs-muldiv.lib; oocc at OOCC_PIN built once and
                                    # cached if OOCC isn't given
cl65 -t oodos -O -I include -o GAME.816 game.c build/oogs.lib
```

A program built with OOCC's `-muldiv` (the NorthBridge's multiply and divide unit) links `build/oogs-muldiv.lib`, GS
built the same way, in place of `build/oogs.lib`. Its fixed point (`gsf_`, oogs issue 37: 16.16 multiply and divide
with id Software's FixedMul's and FixedDiv's answers) is then on the unit.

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
    gsl_begin(gsd_back());                  /* a draw list into the back buffer */
    draw_world();                           /* gsl_fill, gsl_keyed, gsl_text ... */
    gsl_submit(GSL_WAIT);
    gsd_flip();                             /* at the vertical blank */
}
gs_shutdown();
```

[docs/reference.md](docs/reference.md), [docs/drawing.md](docs/drawing.md), [docs/transfers.md](docs/transfers.md),
[docs/sound.md](docs/sound.md), [docs/rendering.md](docs/rendering.md), [docs/jobs.md](docs/jobs.md) and
[docs/ooap.md](docs/ooap.md) are the programmer's reference: every call, its records and errors, and what today's
OODOS sets the limits of (the flip waits for the blank in the call until OODOS has vertical blank events; the input area
is GS's own, up to date at each poll). [docs/transfers.md](docs/transfers.md#how-data-moves-on-the-oo-2), "How data
moves on the OO-2", says how files, pictures and sounds reach memory and the cards by DMA, and which call to use when.
The tests run on the emulated OO-2 under OODOS ([test/README.md](test/README.md)); [CHANGELOG.md](CHANGELOG.md) says
what each step added.

Licence and trademarks
----------------------

MIT ([LICENSE](LICENSE)); [THIRD-PARTY.md](THIRD-PARTY.md) lists what was taken from others (nothing). The One Off
names and logos (OOGS and the rest) are trademarks of One Off Endeavors, LLC, not under the licence:
[TRADEMARKS.md](TRADEMARKS.md).
