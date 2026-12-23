/* gs/gsp.h: OOGS's sprites, tiles and fonts, prefix gsp_. Included by gs.h.
 *
 * Sprites: the card's 64, drawn from one surface of images. GS keeps a shadow of the sprite table: the gsp_ calls
 * change the shadow, at no OODOS call, and gsp_send gives the card the entries changed, in one call (VID_SPRITES),
 * once a frame. On today's OODOS (2.14) it is sent at the flip, as near the blank as GS can: gsp_flip is gsd_flip
 * then gsp_send, so the entries go just after the flip's wait for the vertical blank returns, early in the blank
 * that shows the new frame, but not certainly within it (a busy machine may delay the call past the blank's end, and
 * a sprite then moves a little down the frame). With gsd_interval(0) the flip doesn't wait for the blank, and the
 * sprites lead the frame they belong to by up to a frame. When OODOS has vertical blank events (O3, oodos issue 199)
 * GS sends them in the blank itself.
 *
 * The display taken afresh (gsd_mode after gsd_close): OODOS gives a sprite table with every entry off and no image
 * surface, so GS marks every entry to be sent again and forgets the image surface: gsp_images again before
 * gsp_load (GS_E_STATE until then). The same when the image surface is freed, or at gs_shutdown, which also forgets
 * the banks, the shadow and the animations.
 *
 * A sprite's image is one of a bank's: a run of same-sized images in the image surface, each starting on a 256-byte
 * boundary, as the card finds them. The easy image surface is 256 pixels wide at GS_I8: each of its rows is one of
 * the card's 256-byte units, so a bank's image n is at row offset + n x step. gsp_load puts images there.
 * Animation: a list of a bank's images, each shown for some frames, played on a sprite by gsp_animate.
 *
 * Positions are the card's: 10 bits each way, wrapping at 1,024, so a sprite at x -8 is 8 pixels off the left edge.
 * Without GSP_FULL they are in 320 x 240's units, each pixel 2 x 2 on the screen; with it (and gsp_images's
 * GSP_FULL) in the screen's own pixels.
 *
 * Tiles: a tile layer, one of the card's two, shows a map of tiles (8 x 8 or 16 x 16, 4 or 8 bits a pixel) from a
 * surface of tiles, doubled (320 x 240 in a 640 x 480 mode). GS makes the map's surface and sets the layer; the
 * program puts entries in the map, or gives a world, a map as large as it likes in its own memory, which GS
 * scrolls across, putting the rows and columns that come into view into the card's map as they do.
 *
 * Fonts: OODOS's (FNT_OPEN), installed on the system volume, or the console's. Text is drawn by a draw list
 * (gsl_text) into any surface.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSP_H
#define GS_GSP_H

#include <stdint.h>
#include "../gs.h"           /* gs_rect, gss_surface: gs.h first, whichever a program includes */

/* ---- sprites -------------------------------------------------------------------------------------------------- */

#define GSP_SPRITES  64u     /* the card's sprites; 0 is in front of 1, and so on */
#define GSP_BANKS    16u     /* GS's banks of images */

/* gsp_images's flags */
#define GSP_FULL     0x8000u /* also a sprite's attribute: full-resolution positions (the screen's pixels) */

/* A sprite's attributes, gsp_set's `attr`: */
#define GSP_HFLIP    0x0001u /* the image turned left to right */
#define GSP_VFLIP    0x0002u /* top to bottom */
#define GSP_BEHIND   0x0004u /* its depth: behind both layers */
#define GSP_BETWEEN  0x0008u /* between layer 0 and layer 1 */
#define GSP_FRONT    0x000Cu /* in front of both (the depth 0 is off: gsp_set with none hides the sprite) */
#define GSP_GROUPS(g)  (((g) & 15u) << 4)   /* its collision groups, 4 bits */
#define GSP_PALOFS(p)  (((p) & 15u) << 8)   /* a 4-bit image's palette offset: its pixels' entries + 16 x p */
/* and GSP_FULL */

/* An animation: images of one bank, each shown for `ticks` frames. */
struct gsp_anim {
    uint16_t len;      /* the record's bytes (sizeof), set by the program: GS reads this much */
    const uint16_t *images; /* the bank's image numbers, in order */
    uint16_t count;    /* how many */
    uint16_t ticks;    /* frames each is shown, 1 at least */
    uint16_t flags;    /* GSP_LOOP: start again after the last; else stay on it */
};
#define GSP_LOOP     0x0001u

/* The sprites' images: surface `s` (0: the sprites off), shown with `flags` (GSP_FULL: each entry's GSP_FULL
 * counts). Turns the sprites on; the table as it was. Takes effect at the next vertical blank. Errors: GS_E_STATE
 * (no display), OODOS's. */
unsigned gsp_images(gss_surface *s, unsigned flags);

/* Bank `bank` (0-15): `count` images, each `w` x `h` pixels (8, 16, 32 or 64 each) at `bpp` bits a pixel (4 or 8),
 * the first at `offset` 256-byte units into the image surface, the next each `step` units on: the image's bytes
 * (w x h x bpp / 8) rounded up to 256s, which gsp_bank returns in *step (may be 0). Needs no display. Errors:
 * GS_E_BADARG. */
unsigned gsp_bank(unsigned bank, unsigned offset, unsigned w, unsigned h, unsigned bpp, unsigned count,
                  unsigned *step);

/* Put `count` of bank `bank`'s images, from image `first`, into the image surface named by gsp_images, from
 * `pixels`: each image's rows one after another, its left pixel first (a 4-bit image: in the byte's high half),
 * the images packed one after the next. Through the aperture. Errors: GS_E_STATE (no image surface),
 * GS_E_BADARG (past the bank or the surface), gss_lock's. */
unsigned gsp_load(unsigned bank, unsigned first, unsigned count, const void *pixels);

/* Sprite `n` (0-63) shows image `image` of bank `bank` at (x, y), with `attr` (a depth, flips, groups, a palette
 * offset, GSP_FULL). A depth of 0 hides it. Stops an animation on it. In the shadow: sent by gsp_send. Errors:
 * GS_E_BADARG. */
unsigned gsp_set(unsigned n, unsigned bank, unsigned image, int x, int y, unsigned attr);

/* Move sprite n, keeping the rest. */
unsigned gsp_move(unsigned n, int x, int y);

/* Show another image of its bank (stops an animation on it). */
unsigned gsp_image(unsigned n, unsigned image);

/* Change its attributes, keeping its image and place. */
unsigned gsp_attr(unsigned n, unsigned attr);

/* Hide sprite n (its depth 0), or every sprite. */
unsigned gsp_hide(unsigned n);
unsigned gsp_hide_all(void);

/* Play animation `a` on sprite n from its first image (the record is the program's, its len set, and must stay
 * while it plays); 0 stops it, the image as it is. Errors: GS_E_BADARG (a len short of the record, an image past
 * the sprite's bank). */
unsigned gsp_play(unsigned n, const struct gsp_anim *a);

/* 1 while sprite n plays an animation (a GSP_LOOP one always; another until its last image has had its ticks). */
unsigned gsp_playing(unsigned n);

/* Move every animation on by `frames` frames (1 a frame, usually): the shadow's images change as they come due. */
unsigned gsp_animate(unsigned frames);

/* Send the shadow's entries changed since the last send, in one OODOS call (nothing changed: no call). Errors:
 * GS_E_STATE (no display), OODOS's. */
unsigned gsp_send(void);

/* gsd_flip, then gsp_send: the sprites changed with the frame, as near its blank as today's OODOS allows (above). */
unsigned gsp_flip(void);

/* Every entry sent again at the next gsp_send (after the display is taken again, say). */
unsigned gsp_resend(void);

/* Sprite n's entry as the card takes it (8 bytes, oodos's Programmer's Guide, chapter 8, "Sprites"), from the
 * shadow; for a program that sends its own. 0 for n out of range. */
const uint8_t *gsp_entry(unsigned n);

/* ---- tiles ---------------------------------------------------------------------------------------------------- */

/* A map entry: tile `n` (0-1,023) and its flips and palette offset. */
#define GSP_TILE(n)        ((uint16_t)((n) & 0x3FFu))
#define GSP_THFLIP         0x0400u
#define GSP_TVFLIP         0x0800u
#define GSP_TPALOFS(p)     ((uint16_t)(((p) & 15u) << 12))

/* gsp_tiles's flags: the layer's CONFIG bits */
#define GSP_T16      0x08u   /* 16 x 16 tiles (else 8 x 8) */
#define GSP_T8BPP    0x10u   /* 8 bits a pixel (else 4) */
#define GSP_MAPW64   0x20u   /* a map 64 tiles across (else 32) */
#define GSP_MAPH64   0x40u   /* 64 down (else 32) */

/* A tile layer, as gsp_tiles sets it up: read its fields, never write them. */
struct gsp_tilemap {
    uint16_t len;      /* in: the record's room (sizeof), set before gsp_tiles; out: the bytes it filled */
    uint16_t layer;    /* 0 or 1 */
    uint16_t config;   /* the layer's CONFIG: GSD_TILE and the GSP_T and GSP_MAP bits */
    uint16_t tile;     /* a tile's side, 8 or 16 */
    uint16_t cols;     /* the card's map: 32 or 64 entries across */
    uint16_t rows;     /* and down */
    uint16_t view_w;   /* the layer's view, in its pixels: the screen's half (320 x 240 in 640 x 480) */
    uint16_t view_h;
    gss_surface *map;  /* the card's map: GS's surface, 2 bytes an entry, a row of cols entries */
    gss_surface *tiles; /* the program's */
    /* a world (gsp_world), and where the card's map holds it */
    const uint16_t *world;
    uint16_t world_w;  /* in tiles */
    uint16_t world_h;
    uint16_t col0;     /* the world's first column in the card's map */
    uint16_t row0;     /* its first row */
    uint16_t x;        /* the view's top left, in the world's pixels (gsp_view) */
    uint16_t y;
    uint16_t gen;      /* GS's: which surface `map` is (a map freed meanwhile is no longer this one) */
};

/* A tile layer on `layer` (0 or 1) showing a map of `tiles` (a surface: tile n at n x its bytes, row by row) with
 * `flags`. `t->len` is set first to the record's room, sizeof(struct gsp_tilemap) or more. GS makes the map (a
 * surface, cleared: every entry tile 0) and shows the layer, scrolled to 0, 0. A tile layer GS made on that layer
 * before is replaced: its map freed, its record no longer a map (GS_E_BADARG). Errors: GS_E_STATE (no display; `t`
 * holds a map still, gsp_tiles_free it first; layer 0 while there are frame buffers, which are its), GS_E_BADARG,
 * gss_alloc's, gsd_layer's. */
unsigned gsp_tiles(struct gsp_tilemap *t, unsigned layer, gss_surface *tiles, unsigned flags);

/* The layer hidden and its map freed. A map freed otherwise (a later gsp_tiles on its layer, gs_shutdown, the
 * display given back) leaves `t` no longer a map: the tile calls refuse it (GS_E_BADARG). */
unsigned gsp_tiles_free(struct gsp_tilemap *t);

/* An entry of the card's map, at column `col`, row `row` (within cols x rows). Through the aperture. */
unsigned gsp_tile_put(struct gsp_tilemap *t, unsigned col, unsigned row, uint16_t entry);

/* A rectangle of entries, `w` x `h` from (col, row), from `entries`, its rows `pitch` entries apart (0: w). */
unsigned gsp_tile_rect(struct gsp_tilemap *t, unsigned col, unsigned row, unsigned w, unsigned h,
                       const uint16_t *entries, unsigned pitch);

/* The layer's scroll, in its pixels, wrapping at the map's size. */
unsigned gsp_tile_scroll(struct gsp_tilemap *t, unsigned x, unsigned y);

/* A world: `w` x `h` entries in the program's memory (it may be larger than 64 KB, and must stay while it is
 * shown), shown from its top left. Its tiles beyond its edges show as entry 0. Needs a map at least a tile wider
 * and taller than the view (8 x 8 tiles: 64 x 64; 16 x 16: 32 x 32 does in 640 x 480). Errors: GS_E_BADARG (the
 * map too small for the view), gsp_view's. */
unsigned gsp_world(struct gsp_tilemap *t, const uint16_t *world, unsigned w, unsigned h);

/* Scroll the world so the view's top left is its pixel (x, y): the rows and columns that come into view put in the
 * card's map (a step of a tile or two costs a row or column of entries; a jump, the whole map), then the layer
 * scrolled. A jump is slow for now: up to 4,096 entries, each through the aperture with a 32-bit multiply for its
 * place in the world, so a game that jumps (a new level, a teleport) does it between frames. Errors: GS_E_STATE (no
 * world), gss_lock's, gsd_layer's. */
unsigned gsp_view(struct gsp_tilemap *t, unsigned x, unsigned y);

/* ---- fonts ---------------------------------------------------------------------------------------------------- */

/* A font, for gsl_text. 0 in place of one is the console's. */
struct gsp_font {
    uint16_t len;      /* the record's bytes (sizeof): set by gsp_font_open and gsp_font_console */
    uint16_t handle;   /* the card's: OODOS's font number, or 0 the console's */
    uint8_t width;     /* its cell, in pixels: the card draws each character 8 across whatever its width */
    uint8_t height;
};

/* Open a font installed on the system volume by its family and cell (`name` "Gohufont", w 8, h 14; 0 x 0: 8 x 16),
 * or a PSF2 file by its path (a name holding ':' or '/'; 0 x 0: its own), into *f (OODOS's FNT_OPEN). Cells up to
 * 8 x 16 (GS_E_UNSUPP over that, as OODOS says it). `f->len` is set first, sizeof(struct gsp_font) or more. Errors:
 * GS_E_BADARG, OODOS's (GS_E_NOFUNC before OODOS 2.9, GS_E_NOTFOUND, GS_E_BADFONT, GS_E_UNSUPP, GS_E_BADNAME). */
unsigned gsp_font_open(const char *name, unsigned w, unsigned h, struct gsp_font *f);

/* Close it (OODOS closes what a program leaves open, however it ends). The console's needs no close. */
unsigned gsp_font_close(struct gsp_font *f);

/* *f the console's font, 8 x 16 (DRAWTEXT's font 0). */
void gsp_font_console(struct gsp_font *f);

/* The pixels `s` takes across in a font (0: the console's): 8 a character. */
unsigned gsp_text_width(const struct gsp_font *f, const char *s);

#endif
