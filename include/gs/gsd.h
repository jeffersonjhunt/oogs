/* gs/gsd.h: OOGS's display, prefix gsd_. Included by gs.h.
 *
 * The screen: its mode, the frame buffers (front and back) and the flip between them, the palette and fades, and
 * the card's two layers. GS takes the display (OODOS's VID_OPEN) at gsd_mode and gives it back at gsd_close or
 * gs_shutdown; OODOS gives it back however the program ends.
 *
 * The frame buffers are shown on layer 0, behind layer 1, which is the program's for whatever goes over the frame
 * (a status bar, text, tiles: gsd_layer).
 *
 * The flip on today's OODOS (2.14): the back buffer is named as layer 0's surface, which the card takes at the next
 * vertical blank, and gsd_flip waits for that blank (the card's VSYNC) before it returns, so the buffer that was
 * shown is free to draw into. The program waits in the call: a flip that returns at once and an event at the blank
 * need OODOS's vertical blank events (O3, oodos issue 199), and come with them.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSD_H
#define GS_GSD_H

#include <stdint.h>

/* An entry of the card's list of screen modes. */
struct gsd_modeinfo {
    uint16_t len;      /* in: the room (sizeof); out: the bytes filled */
    uint16_t index;    /* the entry */
    uint16_t count;    /* the entries in the list */
    uint16_t width;    /* pixels a line */
    uint16_t height;   /* lines a frame */
    uint16_t refresh;  /* frames a second, in hundredths (5,994 is 59.94) */
};

/* The screen as GS has it. */
struct gsd_screen {
    uint16_t len;      /* in: the room (sizeof); out: the bytes filled */
    uint16_t mode;     /* the card's mode shown, an index into its list */
    uint16_t width;    /* the screen's pixels */
    uint16_t height;
    uint16_t refresh;  /* in hundredths of a hertz */
    uint16_t buffers;  /* frame buffers, 0 none */
    uint16_t config;   /* the frame's layer: its CONFIG byte (GSD_ types and bits below) */
    uint16_t interval; /* vertical blanks a frame is shown for, at least (gsd_interval) */
};

/* A layer's settings, as OODOS's VID_LAYER takes them. `which` says what a call changes; the rest is ignored. */
struct gsd_layer {
    uint16_t len;      /* in: the record's bytes (sizeof); a field past it is left as it was, its `which` bit dropped */
    uint16_t which;    /* GSD_W_ below */
    uint16_t on;       /* 1 shown, 0 not */
    uint16_t config;   /* the card's CONFIG byte: a type (GSD_TEXT80 ... GSD_DIRECT640) and the GSD_CF_ bits */
    uint16_t map;      /* a surface's handle (gss_surface's handle), or 0 */
    uint16_t tile;     /* a surface's handle, a font's handle, or 0 */
    uint16_t hscroll;  /* 0-1,023 pixels */
    uint16_t vscroll;
    uint16_t palofs;   /* 0-255 */
};

#define GSD_W_ON      0x0001u
#define GSD_W_CONFIG  0x0002u
#define GSD_W_MAP     0x0004u
#define GSD_W_TILE    0x0008u
#define GSD_W_SCROLL  0x0010u
#define GSD_W_PALOFS  0x0020u

/* The layer types (CONFIG bits 2-0) and bits: the card's (OODOS 2.x Programmer's Guide, chapter 8, "Layers"). */
#define GSD_TEXT80     0u
#define GSD_TEXT40     1u
#define GSD_TILE       2u
#define GSD_BITMAP256  3u
#define GSD_BITMAP512  4u
#define GSD_MONO       5u
#define GSD_BITMAP640  6u
#define GSD_DIRECT640  7u
#define GSD_CF_TILE16   0x08u
#define GSD_CF_WIDE     0x08u /* on bitmap 256: 320 across, doubled (caps GSC_WIDE256) */
#define GSD_CF_TILE8BPP 0x10u
#define GSD_CF_MAPW64   0x20u
#define GSD_CF_MAPH64   0x40u
#define GSD_CF_BLINK    0x80u

/* An entry of the card's list of modes, 0 its first (the card's default, 640 x 480). Needs no display. */
unsigned gsd_modeinfo(unsigned index, struct gsd_modeinfo *m);

/* The screen mode `width` x `height` (0 x 0: the card's default, its first entry): the display taken in it, or, if
 * GS holds it, changed to it at the next vertical blank. A change frees the frame buffers, which were the old
 * mode's: gsd_buffers again. The palette and the layers are as the program left them. Errors: GS_E_NOMODE, OODOS's
 * (GS_E_BUSY: another program holds the display; GS_E_NODEV). */
unsigned gsd_mode(unsigned width, unsigned height);

/* `count` frame buffers (1 single, 2 front and back, 3 triple), each `width` x `height` (0 x 0: the screen's) in
 * `format`, shown on layer 0 by the layer that shows them on this card:
 *   the screen's size, GS_I8        bitmap 640 (in an 800 x 600 mode, the whole screen)
 *   the screen's size, GS_I1        mono
 *   the screen's size, GS_RGB444    direct 640 (one buffer fits the card; the aperture doesn't take it)
 *   320 x 200 or 240, GS_I8         bitmap 256 WIDE, doubled across the whole 640 (caps GSC_WIDE256); a
 *                                   200-row frame is made 240 rows, the layer's own, the 40 below entry 0
 *   256 x 240, GS_I8                bitmap 256, doubled and centred
 *   512 x 480, GS_I4                bitmap 512, centred
 * Each buffer is cleared (palette entry 0); the front is shown; buffers there were are freed first. An I8 frame of
 * 64 KB or less as asked (320 x 200) is a GSS_BANK surface where the card has BANK. Errors: GS_E_STATE (no
 * display), GS_E_FORMAT, GS_E_BADARG (a count), OODOS's. */
unsigned gsd_buffers(unsigned count, unsigned width, unsigned height, unsigned format);

/* The frame buffer shown, and the one to draw into (the same one with a single buffer); 0 without buffers. */
gss_surface *gsd_front(void);
gss_surface *gsd_back(void);

/* Show the back buffer: it is unlocked (every lock) and taken out of the aperture (the card keeps a shown
 * surface's room there until the layer lets it go, which the next back buffer needs), named as layer 0's surface,
 * which the card takes at the next vertical blank, and the call waits for that blank and for gsd_interval's and
 * gsi_pace's, then returns with the buffers turned: the one shown is the front, the next to draw into the back.
 * With one buffer, only the waits. The frame counter (gsi_frame) counts each flip. Errors: GS_E_STATE (no
 * buffers), OODOS's. */
unsigned gsd_flip(void);

/* Each frame shown for at least `n` vertical blanks (1 by default: as fast as the screen); 0 doesn't wait for the
 * blank at all (the layer still takes the buffer at the next one, so a fast loop may draw into the one shown). */
unsigned gsd_interval(unsigned n);

/* Wait for the start of the next vertical blank (the card's VSYNC; without it, a frame's time by gsi_ms). */
unsigned gsd_vsync(void);

/* The palette: `count` entries from `first` (first + count 256 at most), as $0RGB words, the card's 12-bit colour.
 * A change shows from the next line the card draws. */
unsigned gsd_palette(unsigned first, unsigned count, const uint16_t *rgb);
/* The same from 24-bit colours, R, G and B bytes each (DOOM's PLAYPAL's layout), rounded to the card's 12 bits. */
unsigned gsd_palette24(unsigned first, unsigned count, const uint8_t *rgb);
/* Read entries back. */
unsigned gsd_palette_get(unsigned first, unsigned count, uint16_t *rgb);

/* A fade: entries `first` to first + count - 1 set to `from` blended with `to` (each count $0RGB words) at `level`
 * 0-256: 0 is `from`, 256 `to`, each channel rounded to nearest. A fade to black is `to` all 0, called each frame
 * with the level rising; `from` and `to` are the program's, and the card's palette changes. */
unsigned gsd_fade(unsigned first, unsigned count, const uint16_t *from, const uint16_t *to, unsigned level);

/* A layer, 0 or 1, set as `l->which` says (`l->len` set first). Layer 0 is the frame buffers' while there are
 * buffers: a program changes its scroll or palette offset, and its map only to show its own surface (gsd_flip names
 * the back buffer again). When the buffers are freed (gsd_mode, gsd_buffers, gsd_close, gs_shutdown) layer 0 is
 * turned off and names nothing first. Errors: GS_E_BADARG (a layer past 1, l->len under 4), GS_E_STATE, OODOS's. */
unsigned gsd_layer(unsigned layer, const struct gsd_layer *l);
/* Shortcuts: a layer's scroll, and shown or not. */
unsigned gsd_scroll(unsigned layer, unsigned hscroll, unsigned vscroll);
unsigned gsd_show(unsigned layer, unsigned on);

/* The border's colour, a palette entry: what shows outside a layer's area. */
unsigned gsd_border(unsigned entry);

/* The screen as GS has it; `s->len` set first. GS_E_STATE when no display is held. */
unsigned gsd_info(struct gsd_screen *s);

/* Give the display back (OODOS's VID_CLOSE): the frame buffers freed, the console's screen back. The program's
 * other surfaces are kept, unmapped, as OODOS keeps them, for a gsd_mode after. */
unsigned gsd_close(void);

#endif
