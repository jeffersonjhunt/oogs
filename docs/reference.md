# OOGS programmer's reference

OOGS ("GS") is a static library a program links: `build/oogs.lib`, with the headers in `include/`. A program includes
`<gs.h>` alone, which brings the modules' headers. This reference covers G1: the core (`gs_`), the display (`gsd_`),
surfaces (`gss_`), transfers (`gst_`), and input and timing (`gsi_`); [drawing.md](drawing.md) covers G2: draw lists
(`gsl_`) and sprites, tiles and fonts (`gsp_`); [transfers.md](transfers.md) covers G3: transfers by DMA, loads from
files, and how data moves on the OO-2, sound's loads and streams too; [sound.md](sound.md) covers G4: sound (`gsn_`);
[rendering.md](rendering.md) covers G5: scaled columns and runs (`gsr_`: walls, sprites, overlays); [jobs.md](jobs.md)
covers jobs (`gsj_`): a frame's work on both CPUs; [ooap.md](ooap.md) covers the OO-AP's jobs (`gsa_`). The headers say
the same of each call, beside its declaration; where the two differ, that is a fault to fix.

- [Building a program with GS](#building-a-program-with-gs)
- [The rules every call keeps](#the-rules-every-call-keeps)
- [The frame loop](#the-frame-loop)
- [Core: gs_](#core-gs_)
- [Display: gsd_](#display-gsd_)
- [Surfaces: gss_](#surfaces-gss_)
- [Transfers: gst_](#transfers-gst_)
- [Input and timing: gsi_](#input-and-timing-gsi_)
- [Fixed point: gsf_](#fixed-point-gsf_)
- [Which calls a job may make](#which-calls-a-job-may-make)
- [What today's OODOS sets the limits of](#what-todays-oodos-sets-the-limits-of)

## Building a program with GS

GS needs OOCC 1.17.0 or later (its scalers' lock is a C11 mutex, `<threads.h>`; `-muldiv` and `<ooap.h>` are
1.17.0's), and OODOS 2.12 or later (screen modes) on the OO-2; jobs run on more than one CPU from OODOS 2.17
(threads):

```
cl65 -t oodos -O -I <oogs>/include -o GAME.816 game.c <oogs>/build/oogs.lib
```

A program built with OOCC's `-muldiv` (the NorthBridge's multiply and divide unit, chipset revision 7: OOCC's
`doc/guide/cc65.md`) links `oogs-muldiv.lib`, GS built the same way, in its place:

```
cl65 -t oodos -O -muldiv -I <oogs>/include -o GAME.816 game.c <oogs>/build/oogs-muldiv.lib
```

Its calls are `oogs.lib`'s and give the same answers; its multiplies and divides are on the unit, `gsf_`'s
([below](#fixed-point-gsf_)) among them. It forces in OOCC's `__oocc_muldiv`, so it links only with `-muldiv`, and
such a program stops at its start on an older chipset with OOCC's message. A program built without `-muldiv` links
`oogs.lib`, which never touches the unit.

`-t oodos` is OOCC's LARGE model, the one OODOS's programs use; GS is built in it and links into no other. GS's code is
in the `LIBCODE2` segment, the second library bank, so it takes nothing from the bank the program's own `CODE` fills nor
from OOCC's C library's `LIBCODE`: each has a bank of its own, up to 64 KB, which OODOS loads where it chooses. Every
call between them is long (`JSL` and `RTL`), as every call in the LARGE model is. A `.816` has at most 16 segments, so a
program linking GS has one fewer for its own code: `CODE` to `CODE13` (OOCC's `doc/oodos.md`, "How much code"). Its
data (about 3.8 KB: its surface table, the input area and the events kept and those read between polls, and its table of
the sound card's objects) is in the program's data bank. GS calls OODOS through OOCC's `<oodos.h>` (`oodos_call`), so a
program needs nothing else of OODOS's to link it.

Assembly calls GS by the same convention, OOCC's (its `spec/abi-65816.md`): the first argument in A (and X), the rest
on the stack, `JSL` to the call's name with a `_` before it.

## The rules every call keeps

- **A call returns 0 or an error.** OODOS's errors come through as OODOS numbers them (`GS_E_BADARG` 2,
  `GS_E_APERTURE` 25 and the rest in `gs.h`); GS's own are from `$80`: `GS_E_VERSION`, `GS_E_INIT` (gs_init not
  called, or twice), `GS_E_STATE` (not now: no display, no buffers, a surface not locked), `GS_E_NOMODE`,
  `GS_E_FORMAT`, and G4's `GS_E_HELD` (another program holds the sound card); G5d passes OODOS 2.18's `GS_E_NOJOB`
  (`$1B`) through. The few calls that return something
  else say so: `gss_addr`, `gsi_event`, `gsi_ms`, `gsi_frame`, `gsd_front`, `gsd_back`, `gs_caps`, `gsi_state`,
  and G4's `gsn_playing`, `gsn_music_state`, `gsn_stream_need` and `gsn_stream_state`.
- **A record grows only at its end.** Every record GS fills (`gs_caps`, `gsd_modeinfo`, `gsd_screen`, `gsi_state`)
  starts with `len`: the program sets it to `sizeof` the record it was built with, and GS fills that much, setting
  `len` to the bytes filled. A record the program gives (`gsd_layer`, `gsn_sample`, `gsn_stream`) starts with `len` too: GS reads that much, and
  a field past it is one the program didn't know. A later GS adds fields after the last, never otherwise.
- **The published records are read, not written.** `struct gss_surface` and `struct gsi_state` are GS's; a program
  reads their fields. Anything named `gs__` is private.
- **GS calls OODOS a few times a frame, never per pixel.** A call into GS is a `JSL`; an OODOS call costs far more.
  `gsd_flip` makes two or three, `gsi_poll` one or two, a lock one.

## The frame loop

```c
#include <gs.h>

struct gs_caps caps = { sizeof caps };
struct gsi_state in = { sizeof in };

gs_init(GS_VERSION, &caps);
gsd_mode(640, 480);
gsd_palette(0, 16, my_colours);
gsd_buffers(2, 0, 0, GS_I8);                /* front and back, the screen's size, a byte a pixel */
gsi_pace(35);                               /* the game's rate */
while (!quit) {
    gss_surface *back = gsd_back();
    uint8_t *p;

    gsi_poll(&in);                          /* the keys held, the mouse; events for gsi_event */
    update_game(&in);
    gss_lock(back, (void **)&p);            /* the back buffer in the aperture */
    draw_world(back);                       /* by gss_addr, or by gst_upload from memory */
    gsd_flip();                             /* unlocks it, shows it at the vertical blank */
}
gs_shutdown();
```

A 640 x 480 buffer is 300 KB and crosses banks: reach a row by `gss_addr(back, 0, y)` as a number, then a pointer.
A 320 x 200 frame (`gsd_buffers(2, 320, 200, GS_I8)`) is one bank where the card has BANK, so a C pointer reaches all
of it by its own arithmetic.

## Core: gs_

### gs_init

`unsigned gs_init(unsigned version, struct gs_caps *caps)`

The first call. `version` is `GS_VERSION` as the program was built: a program built for another major, or a later
minor, is refused (`GS_E_VERSION`). `caps` (may be 0) is filled as its `len` allows. GS reads OODOS's version and its
groups' interfaces (`OS_VERSION`), the video card (`VID_INFO`, `VID_MODE`), the cards fitted (`OS_CARDS`, for the USB
card), the OO-AP (`AP_INFO`) and the sound card (`SND_INFO`). It takes nothing: the display is `gsd_mode`'s, the input
device `gsi_open`'s and the sound card `gsn_open`'s.
With a video card, GS needs OODOS 2.12 or later (the video group's interface 4: the card's list of modes, which
`gsd_mode` chooses from); before it, `gs_init` returns `GS_E_UNSUPP` and GS isn't started. `gs_init` sets
`gsd_interval` back to 1 and `gsi_pace` to off.

The caps, `struct gs_caps`:

| Field | What |
|---|---|
| `len` | in: the room; out: the bytes filled |
| `version` | GS's version, linked (`GS_VERSION`'s form: major high, minor low) |
| `os_version` | OODOS's: major high, minor low (`$020E` is 2.14) |
| `flags` | `GSC_` below |
| `vid_iface`, `in_iface`, `tm_iface` | OODOS's video, input and timing groups' interface versions (0: none) |
| `vid_fw` | the video card's firmware, major high, minor low |
| `vid_features` | its `DP_FEATURES`: byte 0 (the protocol's) low, byte 2 (video's) high |
| `vid_mem` | its memory in 64 KB units |
| `vid_free` | its memory free at `gs_init`, in bytes |
| `ap_base`, `ap_size` | the aperture: `$F00000`, 512 KB |
| `modes` | the screen modes the card lists |
| `snd_iface`, `snd_fw`, `snd_features`, `snd_mem`, `snd_free` | (G4) the sound card: [sound.md](sound.md#the-card) |
| `flags2` | (G5) `GSC2_` below |
| `vid_features2` | (G5) the video card's `DP_FEATURES` byte 3 (the video class's second) low, byte 4 high, from `OS_CARDS` |
| `ap_fw` | (G5) the OO-AP's firmware, major high, minor low (0: none, or one OODOS doesn't drive) |
| `ap_features` | (G5) its `DP_FEATURES`: byte 0 (the protocol's) low, byte 2 (the card's) high |

| Flag | Value | What |
|---|---|---|
| `GSC_VIDEO` | `$0001` | a video card is up |
| `GSC_DRAW` | `$0002` | its draw commands and VSYNC (the feature DRAW) |
| `GSC_MODES` | `$0004` | its list of screen modes (MODES) |
| `GSC_CURSOR` | `$0008` | its text cursor (CURSOR) |
| `GSC_POINTER` | `$0010` | its mouse pointer (POINTER) |
| `GSC_WIDE256` | `$0020` | bitmap 256's WIDE: 320 across (WIDE256, firmware 1.1) |
| `GSC_BANK` | `$0040` | surfaces held at a bank's start (BANK, firmware 1.1) |
| `GSC_RECT` | `$0080` | OODOS moves rectangles by DMA (`VID_WRITE`, `VID_READ`); GS uses them from G3 |
| `GSC_INPUT` | `$0100` | a USB card OODOS drives: the keyboard and mouse |
| `GSC_INWAIT` | `$0200` | `IN_WAIT` (OODOS 2.7) |
| `GSC_OOAP` | `$0400` | an OO-AP is fitted |
| `GSC_VBLANK` | `$0800` | vertical blank as an event: not in OODOS yet (O3, oodos issue 199); 0 |
| `GSC_SOUND` | `$1000` | a sound card is up (G4: `gsn_open`) |

| `flags2` | Value | What |
|---|---|---|
| `GSC2_SCOL` | `$0001` | the video card's scaled-column command (V4, oo-2 issue 42), and OODOS's `VID_DRAW` takes it: `gsr_cols` on the card ([rendering.md](rendering.md)). No card or OODOS has it yet: 0 |
| `GSC2_APJOB` | `$0002` | an OO-AP OODOS drives (`GSC_OOAP`), and OODOS gives programs its jobs and overlays (group `$15`'s interface 2, OODOS 2.18): `gsa_open` can take it ([ooap.md](ooap.md)) |

Errors: `GS_E_VERSION`, `GS_E_INIT` (called twice), `GS_E_BADARG` (`caps->len` under 2).

### gs_caps

`const struct gs_caps *gs_caps(void)`: GS's own copy, whole; 0 before `gs_init`.

### gs_shutdown

`unsigned gs_shutdown(void)`: the OO-AP given back if `gsa_open` took it (`gsa_close`), the sound card given back (`gsn_close`), the input device given back, every surface GS made freed, the display given back. The
program leaves nothing behind; OODOS would do the same at its end however it ended. Surfaces left after `gsd_close`
are freed too: OODOS frees a surface only for the program holding the display, so GS takes it back for the moment, in
the mode shown (`VID_OPEN` with `VSM_CURRENT`), frees them and gives it back; if another program holds it then, OODOS
frees them at the program's end. `gs_init` may be called again.

## Display: gsd_

GS holds the display from `gsd_mode` to `gsd_close` or `gs_shutdown`. The frame buffers are shown on **layer 0**;
**layer 1** is the program's, over them.

### gsd_modeinfo

`unsigned gsd_modeinfo(unsigned index, struct gsd_modeinfo *m)`: entry `index` of the card's list (0 is its default,
640 x 480): `count`, `width`, `height`, `refresh` in hundredths of a hertz. Needs no display.

### gsd_mode

`unsigned gsd_mode(unsigned width, unsigned height)`: the card's mode of that size (0 x 0: its first), taken with the
display (`VID_OPEN`), or changed to (`VID_SCREEN`) at the next vertical blank if GS holds it. A change frees the frame
buffers, which were the old mode's; call `gsd_buffers` again. The palette and layer 1 stay as they were. The mouse's
area (`gsi_mouse_area`) becomes the screen. Errors: `GS_E_NOMODE`; OODOS's (`GS_E_BUSY`: another program holds the
display; `GS_E_NODEV`; `VID_MODE`'s, when the mode taken can't be read back: the display is held, its size not
known).

### gsd_buffers

`unsigned gsd_buffers(unsigned count, unsigned width, unsigned height, unsigned format)`: 1, 2 or 3 frame buffers,
`width` x `height` (0 x 0: the screen's), shown on layer 0 by the layer the card has for them:

| Frame | Layer |
|---|---|
| the screen's size, `GS_I8` | bitmap 640 (the whole screen at 800 x 600 too) |
| the screen's size, `GS_I1` | mono |
| the screen's size, `GS_RGB444` | direct 640 (one buffer: two don't fit the card's limits, and the aperture takes none) |
| 320 x 200 or 320 x 240, `GS_I8` | bitmap 256 WIDE, 320 across doubled to 640 (`GSC_WIDE256`). A 200-row frame is made 240 rows, the layer's own; the 40 below are entry 0 |
| 256 x 240, `GS_I8` | bitmap 256, doubled and centred |
| 512 x 480, `GS_I4` | bitmap 512, centred |

Each buffer is cleared; the front is shown, the scroll 0. Buffers there were are freed first. An I8 frame of 64 KB or
less as asked (320 x 200 is 64,000 bytes) is made `GSS_BANK` where the card has BANK, so its rows are in one bank.
Errors: `GS_E_STATE` (no display), `GS_E_FORMAT` (no layer shows it on this card), `GS_E_BADARG` (the count),
OODOS's (`GS_E_NOMEM`, `GS_E_FULL`).

### gsd_front, gsd_back

`gss_surface *gsd_front(void)`, `gss_surface *gsd_back(void)`: the buffer shown and the one to draw into (the same
with one buffer); 0 without buffers. They change at each flip: ask after it.

### gsd_flip

`unsigned gsd_flip(void)`: the back buffer unlocked (every lock) and taken out of the aperture, the pace waited for (`gsi_pace`), the buffer named
as layer 0's surface (`VID_LAYER`), which the card takes at the next vertical blank, and `gsd_interval`'s blanks waited
for (the card's VSYNC); then the buffers turn and the frame counter counts one. With one buffer, only the waits.

**On today's OODOS the flip waits in the call** until the blank: the buffer that was shown is free to draw into when
it returns. A flip that returns at once, the program drawing on while the card waits for the blank, needs vertical
blank events from OODOS (O3, oodos issue 199), and comes with them; the OODOS GS's tests run on (the Makefile's
`OODOS_PIN`, after 2.17) has none.

### gsd_interval, gsd_vsync

`unsigned gsd_interval(unsigned n)`: each flip waits for `n` vertical blanks after the buffer is named (1 by default).
0 doesn't wait: the card still takes the buffer at the next blank, so the program may then draw into the one shown.

`unsigned gsd_vsync(void)`: the start of the next vertical blank (the card's VSYNC; on a card without `GSC_DRAW`, a
frame's time by the clock).

### The palette

`unsigned gsd_palette(unsigned first, unsigned count, const uint16_t *rgb)`: entries `first` on, as `$0RGB` words,
the card's 12-bit colour. A change shows from the next line the card draws. The program's palette is its own; the
console's comes back at the close.

`unsigned gsd_palette24(unsigned first, unsigned count, const uint8_t *rgb)`: from 24-bit colours, three bytes an
entry (R, G, B, DOOM's PLAYPAL's layout), each rounded to the nearest of 16 levels. When the card has a 24-bit palette
(V7, oo-2 issue 45) this call keeps all 24 bits.

`unsigned gsd_palette_get(unsigned first, unsigned count, uint16_t *rgb)`: read back.

`unsigned gsd_fade(unsigned first, unsigned count, const uint16_t *from, const uint16_t *to, unsigned level)`: the
entries set to `from` blended with `to` at `level`, 0 (`from`) to 256 (`to`), each channel rounded to nearest. A fade
to black is `to` all 0, called each frame with the level rising; a fade in, the other way.

### The layers

`unsigned gsd_layer(unsigned layer, const struct gsd_layer *l)`: layer 0 or 1, set as `l->which` says (`GSD_W_ON`,
`GSD_W_CONFIG`, `GSD_W_MAP`, `GSD_W_TILE`, `GSD_W_SCROLL`, `GSD_W_PALOFS`); what it doesn't name stays as GS last
set it. `config` is the card's CONFIG byte, a type (`GSD_TEXT80` ... `GSD_DIRECT640`) and its bits (`GSD_CF_`);
`map` and `tile` are a surface's `handle` (or, for a text layer's tile, a font's), or 0. Layer 0 is the frame's while
there are buffers: change its scroll and palette offset freely; `gsd_flip` names the back buffer as its map again.
`l->len` is set first, to `sizeof *l`: a field past it is left as it was. When the frame buffers are freed (by
`gsd_mode`, `gsd_buffers`, `gsd_close`, `gs_shutdown`), layer 0 is turned off and names nothing first, so it never
shows a surface made later in the freed one's place.

`unsigned gsd_scroll(unsigned layer, unsigned h, unsigned v)` and `unsigned gsd_show(unsigned layer, unsigned on)`:
the two most used, alone.

`unsigned gsd_border(unsigned entry)`: the palette entry shown outside a layer's area.

### gsd_info, gsd_close

`unsigned gsd_info(struct gsd_screen *s)`: the mode, its size and refresh, the buffers, the frame's layer CONFIG, the
interval.

`unsigned gsd_close(void)`: the frame buffers freed, the display given back (`VID_CLOSE`): the console's screen,
palette and mode return. The program's other surfaces are kept, unmapped (OODOS keeps them), until it frees them
after another `gsd_mode`, or ends.

## Surfaces: gss_

A surface is card memory: a width, a height and a format (`GS_I1`, `GS_I4`, `GS_I8`, `GS_RGB444`). Its rows are
exactly the width times the format's bits apart, rounded up to 16 bits, never padded (OODOS's promise and the card's).
OODOS makes 32 at once, every program's together.

`struct gss_surface`, GS's record: `handle` (the card's, `$0100`-`$011F`, what a layer or a draw command names),
`width`, `height`, `format`, `pitch`, `bytes`, `flags`, `locks`, `addr`.

`unsigned gss_alloc(unsigned w, unsigned h, unsigned format, unsigned flags, gss_surface **out)`: flags `GSS_CLEAR`
(zeroed), `GSS_MAPPABLE` (placed where the aperture reaches), `GSS_BANK` (held at a bank's start whenever mapped: one
of 64 KB or less is in one bank; `GS_E_UNSUPP` without `GSC_BANK`). Needs the display held.

`unsigned gss_free(gss_surface *s)`: freed; the record is gone. GS reuses the record for a later surface, so a
program drops its pointer at `gss_free`: kept, it would reach another surface. A frame buffer is `gsd_close`'s
(`GS_E_STATE`).

`unsigned gss_lock(gss_surface *s, void **addr)`: into the aperture, its first byte's address in `*addr` and
`s->addr`. **GS keeps the aperture's room:** when the card has none, GS unmaps its other surfaces that aren't locked,
the least recently locked first, until it has, so a program locks what it needs and lets GS make the room. With every
other surface locked and still no room: `GS_E_APERTURE`. Locks nest.

`unsigned gss_unlock(gss_surface *s)`: one lock undone. The surface stays mapped, so the next lock is cheap, until GS
needs the room. Each first lock asks OODOS for the address again: a surface the card took back meanwhile (a draw
command named it) is never reached at an old one.

`uint32_t gss_addr(const gss_surface *s, unsigned x, unsigned y)`: the aperture address of a pixel of a locked
surface, a number. A C pointer's arithmetic stays within its bank (OOCC's LARGE model), so a surface without
`GSS_BANK` is reached a row at a time: `(uint8_t *)gss_addr(s, 0, y)`, then the row (a row of 4,096 bytes or less
crosses a bank at most once; `gst_copy` crosses it whole).

`unsigned gss_unmap_all(void)`: every surface not locked unmapped now.

## Transfers: gst_

`unsigned gst_upload(gss_surface *s, const struct gs_rect *r, const void *src, unsigned pitch)` and
`unsigned gst_download(gss_surface *s, const struct gs_rect *r, void *dst, unsigned pitch)`: rectangle `r` of the
surface written from, or read into, the program's memory, its rows `pitch` bytes apart there (0: packed, each row its
width in the format). The rectangle lies inside the surface, and on I1 and I4 starts and ends on whole bytes (x and w
multiples of 8 on I1, of 2 on I4): else `GS_E_BADARG`.

A rectangle goes by DMA (OODOS's `VID_WRITE` and `VID_READ`) when all of these hold:

- OODOS has them: caps `GSC_RECT`, OODOS 2.14;
- it is large enough: packed rows, 64 bytes or more in all (`GST_DMA_MIN`, one call); rows apart in memory, each row
  384 bytes or more (`GST_DMA_ROW_MIN`, one call a row);
- the surface isn't locked;
- the memory is below the aperture (`$F00000`).

Every other one goes through the aperture, the surface locked for the copy and unlocked after (a lock the program
holds stays). `gst_path` forces either. Loads straight from files, `gst_fload` and `gst_fload_path`, are G3's too:
[transfers.md](transfers.md) has them, the times behind the figures above, and how data moves on the OO-2.

`void gst_copy(uint32_t dst, uint32_t src, unsigned n)`: the copy under both, in assembly: `n` bytes between two
24-bit addresses, either or both crossing banks, a word at a time.

## Input and timing: gsi_

### The model

**State in an area read by plain loads, events by calls** (the owner's decision, 2026-12-21), as OOLIB had it on the
OO-1. OODOS 2 keeps no such area for a program, so GS keeps it: each `gsi_poll` reads every event waiting in OODOS's
input queue (`IN_READ`), brings the area up to date by them, and keeps them (64 at most) for `gsi_event`. A frame
costs one poll; reading the area costs nothing.

`struct gsi_state`: `keys[32]` (a bit for each USB HID usage held: `GSI_HELD(st, usage)`), `mods`, `buttons`, `mx`
and `my` (the mouse's place, kept within the screen), `dx`, `dy` and `wheel` (the movement since the poll before),
`devices`, `ms` and `frame` (the clock and the frame count at the poll), and `flags`: `GSI_SF_OPEN`, and
`GSI_SF_LOST` when this poll found events lost to a full queue. Then the keys held are cleared, and the modifiers and
buttons read afresh (`IN_STATUS`). A key still held then reads as up until it is pressed again: the card repeats
only the last key pressed, so that one may come back with its next repeat, and no other does. A `GSI_EV_DEVICE`
event that says the keyboard went clears the keys and modifiers; one that says the mouse went, its buttons.

`struct gsi_event` is OODOS's input event, 16 bytes, as `IN_READ` gives it: `kind` (`GSI_EV_KEY`, `GSI_EV_MOUSE`,
`GSI_EV_GAME`, `GSI_EV_DEVICE`, `GSI_EV_PAD`, and `GSI_EV_SOUND`, the sound card's while GS holds it:
[sound.md](sound.md#the-cards-events-or-the-polled-mode)), `flags` (`GSI_EF_UP`, `GSI_EF_REPEAT`, `GSI_EF_CHAR`, `GSI_EF_LOST`),
`unit`, `mods`, `time`, `code` (a key's usage; the mouse's buttons), `x`, `y`, `z`, `ch` (the character a key made).

### The calls

`unsigned gsi_open(unsigned kinds)`: the input device (`IN_OPEN`), `GSI_KEYS` and `GSI_MOUSE`; the characters typed
are the program's alone unless `GSI_SHARE`. `gsi_poll` and `gsi_wait` open it with keys and the mouse if the program
hasn't. Errors: `GS_E_NODEV` (no USB card), `GS_E_BUSY` (another program has it, or GS has).

`unsigned gsi_close(void)`: given back (and at `gs_shutdown`, and by OODOS at the program's end). While GS holds the
sound card, the device carries the card's events too; closing it puts GS's sound in the polled mode
([sound.md](sound.md#the-cards-events-or-the-polled-mode)).

`unsigned gsi_poll(struct gsi_state *in)`: the area brought up to date; `in` (may be 0) a copy, as its `len` allows.

`const struct gsi_state *gsi_state(void)`: the area itself.

`unsigned gsi_event(struct gsi_event *e)`: the oldest event kept: 1, or 0 when none is. When the 64 kept overflowed,
the oldest went, and the next given carries `GSI_EF_LOST`.

`unsigned gsi_wait(unsigned ms)`: asleep until an event comes or `ms` pass (`IN_WAIT`), then a poll. For a program
with nothing to do until input: an editor, a menu, OOGUI.

`unsigned gsi_mouse_area(unsigned w, unsigned h)`, `unsigned gsi_mouse_at(int x, int y)`: the mouse kept within
`w` x `h` (the screen's at `gsd_mode`), and put somewhere.

### Timing

`uint32_t gsi_ms(void)`: milliseconds since the machine started (`TM_MS`), the clock of every event's `time`.

`uint32_t gsi_frame(void)`: frames shown, `gsd_flip`'s count since `gs_init`.

`unsigned gsi_pace(unsigned hz)` (after `gs_init`: `GS_E_INIT` before): `gsd_flip` shows at most `hz` frames a
second (1-1,000; 0 off, the default): each
frame is due a frame's time (`1000 / hz` ms, the remainder carried) after the one before, and the flip sleeps
(`TM_SLEEP`, the CPU given to others) until it is due before it names the buffer. A frame later than its time isn't
caught up: the next is due a whole frame after it. Wolfenstein 3D runs at 70, DOOM at 35, on a screen of 60.

`unsigned gsi_sleep(unsigned ms)`: `TM_SLEEP`.

## Fixed point: gsf_

`gs/gsf.h` (oogs issue 37): 16.16 numbers, multiplied and divided, for any game that keeps its positions, speeds and
angles so. Complete alone: it needs no `gs_init` and none of GS's state, and a program may include `<gs/gsf.h>` alone.
Both calls are job-safe.

A `gsf_t` is an `int32_t` holding the value times 65,536: `GSF_ONE` is 1.0, `GSF_MAX` and `GSF_MIN` the ends of the
range. Adding, subtracting and comparing are C's own.

**The answers are id Software's FixedMul's and FixedDiv's** (DOOM's source, `m_fixed.c`), bit for bit, so a game
ported from it, or written the same way, gets the same numbers:

`gsf_t gsf_mul(gsf_t a, gsf_t b)`: the 64-bit product shifted right 16 places, its low 32 bits. The shift rounds
toward minus infinity, not toward 0 (`gsf_mul(-1, 1)` is -1), and a product past the range wraps.

`gsf_t gsf_div(gsf_t a, gsf_t b)`: `a * 65536 / b`, toward 0, with id's clamp first: when `|a| >> 14 >= |b|` (the
quotient 16,384 or more, or `b` 0), `GSF_MIN` if `a` and `b` have opposite signs (`a ^ b` negative), else `GSF_MAX`.
`|GSF_MIN|` is taken as id's C takes it, as itself, a negative number: `b = GSF_MIN` always clamps, and `a = GSF_MIN`
never does by that test. Where id's FixedDiv then has no answer (`a = GSF_MIN` with `|b|` below 65,536, `b` 0
among them, or `b` -65,536: the quotient outside 32 bits; DOOM stops there, "FixedDiv: divide by zero"), `gsf_div`
gives the clamp's answer. (With `b` 65,536 the quotient is `GSF_MIN`, the clamp's answer too.)

| | `oogs.lib` | `oogs-muldiv.lib` |
|---|---|---|
| How | OOCC's runtime helpers: four 16-bit products for `gsf_mul`; for `gsf_div`, 32-bit divides below a divisor of 65,536 and the 64-bit divide above | the NorthBridge's unit at 32 bits: one unsigned product or divide, the signs in software, with interrupts off from the first operand to the result |
| Runs on | any OO-2 | chipset revision 7 and later (kit `oo2/0.17`) |
| Cycles a call, measured | about 1,560 for `gsf_mul`, about 2,900 for `gsf_div` | about 60 and 180 |

The cycles are the emulated OO-2's, over seeded operands of every size, less an empty call's (`test_gs_fixed`'s
measurement, `OODOS_MEASURE=1`): reported, not promised.

## Which calls a job may make

A program with threads (its own, or `gsj_`'s workers: [jobs.md](jobs.md)) calls GS from them only where a call is
marked **job-safe**. Every other call is the **main thread**'s: the thread that called `gs_init`. Those keep shared
tables, lock surfaces into the aperture, or make OODOS calls whose results GS reads back. A job draws into memory, or
into a surface the main thread locked; the main thread uploads, flips and waits.

| Calls | Mark |
|---|---|
| `gsr_cols_at` | job-safe: no surface locked, no field of the set written but its scalers' (each made under one lock) |
| `gsr_col_ref`, `gsr_run_ref` | job-safe: plain C on what it is given |
| `gst_copy` | job-safe: a copy in the program's memory |
| `gsf_mul`, `gsf_div` | job-safe: they keep nothing; in `oogs-muldiv.lib` each use of the unit is its CPU's own, with interrupts off |
| `gss_addr` | job-safe for a surface the main thread holds locked |
| `gsj_cpus`, `gsj_done` | job-safe: they read bytes |
| `gsj_open`, `gsj_close`, `gsj_begin`, `gsj_add`, `gsj_go`, `gsj_wait` | main thread (one batch out at a time, the main thread's) |
| `gsa_pack` | job-safe: it writes only its record |
| `gsa_open`, `gsa_close`, `gsa_load`, `gsa_run`, `gsa_go`, `gsa_done`, `gsa_wait` | main thread (OODOS keeps the OO-AP's batch out for the program, not a thread; [ooap.md](ooap.md)) |
| `gs_init`, `gs_caps`, `gs_shutdown` | main thread |
| every `gsd_` call | main thread (`gsd_flip` and `gsd_vsync` sleep there while a worker runs on) |
| `gss_alloc`, `gss_free`, `gss_lock`, `gss_unlock`, `gss_unmap_all` | main thread |
| `gst_upload`, `gst_download`, `gst_path`, `gst_fload`, `gst_fload_path` | main thread (DMA runs beside the CPUs) |
| every `gsi_` call | main thread |
| every `gsl_` call | main thread |
| every `gsp_` call | main thread |
| every `gsn_` call | main thread |
| `gsr_open`, `gsr_close`, `gsr_info`, `gsr_tex_open`, `gsr_tex_close`, `gsr_cols`, `gsr_path`, `gsr_runs` | main thread (`gsr_cols` and `gsr_runs` lock their surface and write the set's `posts`) |

## What today's OODOS sets the limits of

G1 runs on OODOS 2.12 or later and the OO-2's card as they are. Where the design wants more than they give, GS does
the best
they allow, and this is where it will change, without a change to GS's calls:

- **The flip waits.** No vertical blank events yet (O3, oodos issue 199): `gsd_flip` waits in the call for the blank
  (the card's VSYNC), and the frame counter counts flips, not blanks.
- **The input area is GS's, up to date at the poll.** OODOS 2 has no event area for a program. GS's is filled at
  `gsi_poll`, not as each event comes; after events lost to a full queue, the keys held come back with their repeats.
- **The aperture holds one screen-sized frame.** It is 512 KB, and the console keeps some of it. A 640 x 480 I8 buffer
  (300 KB) is locked one at a time: `gsd_flip` takes the back buffer out of the aperture before it shows it, since
  the card keeps a shown surface's aperture room until its layer lets it go, and the next back buffer needs that
  room. An 800 x 600 I8 buffer (480,000 bytes) doesn't fit beside the console's part, so `gss_lock` refuses it
  (`GS_E_APERTURE`): draw it by the card's commands (G2) or by DMA (G3). The same holds for any surface shown on a
  layer: GS can't make room by unmapping it while it is shown.
- **`VID_FLOAD` reads in 4 KB pieces.** A load from a file pays for 16 reads per 64 KB, so today it is slower than
  `FS_READ` in large pieces followed by `gst_upload` ([transfers.md](transfers.md#the-times-measured)). `gst_fload`
  is the same call when OODOS makes it faster.
- **Fades are 12-bit.** Until the card's 24-bit palette (V7).
