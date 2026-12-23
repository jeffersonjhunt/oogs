/* gs_draw.h: OOGS's private declarations for its drawing (draw lists, sprites, tiles, fonts), shared by gsl.c and
 * gsp.c. Nothing here is published: a program never names gs__ anything.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_DRAW_H
#define GS_DRAW_H

#include "gs_int.h"
#include "gs/gsl.h"
#include "gs/gsp.h"

/* OODOS 2.x's functions the drawing calls, beside gs_int.h's (the Programmer's Guide, chapter 3). */
#define GS__FNT_OPEN    0x0501u
#define GS__FNT_CLOSE   0x0502u
#define GS__VID_SPRITES 0x100Bu

/* The card's draw commands (VID_DRAW's VWB_OP), and the most arguments one takes. */
#define GS__VOP_FILL    0x40u
#define GS__VOP_COPY    0x41u
#define GS__VOP_BLIT    0x42u
#define GS__VOP_LINE    0x43u
#define GS__VOP_TEXT    0x44u
#define GS__ARGS_MAX    252u
#define GS__TEXT_MAX    237u    /* DRAWTEXT's characters a command: 252 less its 15 bytes before them */

struct gs__vid_sprites {        /* VID_SPRITES, 10 bytes */
    uint16_t len, first, count;
    const void *buf;
};
#define GS__VDW_SPRITES 0x0001u
#define GS__VDW_SPRIMG  0x0004u
#define GS__VDF_SPRITES 0x0001u
#define GS__VDF_FULL    0x0002u

struct gs__fnt_open {           /* FNT_OPEN, 14 bytes */
    uint16_t len;
    const char *name;
    uint8_t width, height;
    uint16_t font;
    uint8_t fwidth, fheight;
    uint16_t flags;
};

/* The hardware layer's drawing entries, beside gs__hw's (gs_int.h), and as it is: today each is OODOS's call. The
 * seam for OODOS's batched draw call (O2, oodos issue 200): `batch` is 0 until OODOS has it; when it does, gs_init
 * sees it in OODOS's video interface and sets it, and gsl_submit sends a whole list by it, waiting or not, in place
 * of one `draw` a command. */
struct gs__hw_draw {
    unsigned (*draw)(unsigned op, const void *args, unsigned arglen);   /* one command; back once drawn */
    unsigned (*batch)(const uint8_t *cmds, unsigned bytes, unsigned count, unsigned flags); /* O2's: 0 today */
    unsigned (*sync)(void);                                             /* the batches sent drawn: O2's */
    unsigned (*sprites)(unsigned first, unsigned count, const void *entries);
    unsigned (*font_open)(struct gs__fnt_open *b);
    unsigned (*font_close)(unsigned font);
};
extern const struct gs__hw_draw *gs__hwd;

/* gsl.c: a list's command is its operation, its arguments' length, then the arguments. */
#define GS__CMD_HEAD 2u

#endif
