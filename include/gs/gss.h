/* gs/gss.h: OOGS's surfaces, prefix gss_. Included by gs.h.
 *
 * A surface is a block of card memory with a width, a height and a format: the card's own, made by OODOS's
 * VID_ALLOC for the program holding the display. A program reaches its bytes through the aperture by locking it:
 * gss_lock maps it (VID_MAP) and gives its address, and GS keeps track of the aperture's room, unmapping surfaces
 * that aren't locked, least recently locked first, when a lock needs the room. A surface stays mapped after
 * gss_unlock, so locking it again is cheap, until GS needs the room or the card takes it back.
 *
 * A surface shown on a layer keeps its aperture room until the layer lets it go: unmapping it then makes none.
 *
 * The address holds while the surface is locked. A draw command that names the surface takes it back from the
 * aperture (the card draws it): GS's own calls know this; a program that sends one itself through OODOS unlocks
 * the surface first.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSS_H
#define GS_GSS_H

#include <stdint.h>

/* A surface, as GS publishes it: read its fields, never write them. GS keeps the record (gss_alloc gives a pointer
 * to it) until gss_free, gsd_close of a frame buffer, or gs_shutdown. */
struct gss_surface {
    uint16_t handle;   /* the card's handle, $0100-$011F: what OODOS's calls and a layer's MAP or TILE name */
    uint16_t width;    /* pixels */
    uint16_t height;
    uint16_t format;   /* GS_I1, GS_I4, GS_I8 or GS_RGB444 */
    uint16_t pitch;    /* a row's bytes: the width times the format's bits, rounded up to 16 bits, never padded */
    uint32_t bytes;    /* pitch times height */
    uint16_t flags;    /* GSS_ below: as asked, with GSS_MAPPED and GSS_FRAME kept by GS */
    uint16_t locks;    /* how many gss_lock calls wait for their gss_unlock */
    void *addr;        /* while locked: the first byte in the aperture; else 0 */
};
typedef struct gss_surface gss_surface;

/* gss_alloc's flags, and what GS keeps in a surface's flags */
#define GSS_CLEAR     0x0001u /* zeroed */
#define GSS_MAPPABLE  0x0002u /* placed where the aperture reaches, so its first lock doesn't move it */
#define GSS_BANK      0x0004u /* held at a 64 KB bank's start of the aperture whenever it is mapped, so one of 64 KB or
                               * less is in one bank and a C pointer's own arithmetic reaches all of it. Needs
                               * caps GSC_BANK: else GS_E_UNSUPP */
#define GSS_MAPPED    0x0100u /* GS's: in the aperture now */
#define GSS_FRAME     0x0200u /* GS's: one of gsd_buffers's frame buffers (gsd_close frees it) */

/* A surface, `width` x `height` (1-4,096 each), in `format`, with `flags` (GSS_CLEAR, GSS_MAPPABLE, GSS_BANK).
 * *out is GS's record of it. Needs the display held (gsd_mode). Errors: GS_E_STATE (no display), OODOS's
 * (GS_E_BADARG, GS_E_FULL, GS_E_NOMEM, GS_E_UNSUPP). */
unsigned gss_alloc(unsigned width, unsigned height, unsigned format, unsigned flags, gss_surface **out);

/* Free a surface (unlocked or not): its record is gone after, and GS reuses it for a later surface, so drop the
 * pointer here: kept, it would reach another surface. A frame buffer is gsd_close's to free (GS_E_STATE). */
unsigned gss_free(gss_surface *s);

/* Lock a surface into the aperture: *addr (may be 0) its first byte, also in s->addr, its rows s->pitch bytes
 * apart. Locks nest: each wants its gss_unlock. When the aperture has no room, GS unmaps its other surfaces that
 * aren't locked, least recently locked first, until there is. Errors: GS_E_APERTURE (no room even then),
 * OODOS's. A surface without GSS_BANK may cross a bank: gss_addr reaches a byte of it. */
unsigned gss_lock(gss_surface *s, void **addr);

/* Undo one gss_lock. The surface stays mapped until GS needs the room. GS_E_STATE if it isn't locked. */
unsigned gss_unlock(gss_surface *s);

/* The aperture address of pixel (x, y) of a locked surface, as a number: a C pointer's arithmetic stays within its
 * bank, so a byte past a bank's end is reached by its address, `(uint8_t *)gss_addr(s, x, y)`. x counts whole
 * bytes' pixels: on I1 a multiple of 8, on I4 of 2. 0 if the surface isn't locked. */
uint32_t gss_addr(const gss_surface *s, unsigned x, unsigned y);

/* Unmap every surface that isn't locked: the aperture's room given back now, rather than when a lock needs it. */
unsigned gss_unmap_all(void);

#endif
