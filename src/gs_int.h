/* gs_int.h: OOGS's private declarations, shared by its modules. Nothing here is published: a program never names
 * gs__ anything.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_INT_H
#define GS_INT_H

#include <stdint.h>
#include <oodos.h>              /* oocc's: oodos_call, oodos_callp, oodos_a, oodos_x */
#include "gs.h"

/* OODOS 2.x's functions GS calls (the Programmer's Guide, chapter 3), named here with GS__ so that they never meet
 * oodos.h's or os.h's spellings. */
#define GS__OS_VERSION  0x0000u
#define GS__OS_CARDS    0x0008u
#define GS__FS_OPEN     0x0304u
#define GS__FS_CLOSE    0x0305u
#define GS__FS_SEEK     0x0308u
#define GS__VID_INFO    0x1000u
#define GS__VID_OPEN    0x1001u
#define GS__VID_CLOSE   0x1002u
#define GS__VID_ALLOC   0x1003u
#define GS__VID_FREE    0x1004u
#define GS__VID_MAP     0x1005u
#define GS__VID_UNMAP   0x1006u
#define GS__VID_PALSET  0x1007u
#define GS__VID_PALGET  0x1008u
#define GS__VID_LAYER   0x1009u
#define GS__VID_DISPLAY 0x100Au
#define GS__VID_DRAW    0x100Cu
#define GS__VID_FLOAD   0x100Du
#define GS__VID_MODE    0x100Eu
#define GS__VID_SCREEN  0x100Fu
#define GS__VID_WRITE   0x1010u
#define GS__VID_READ    0x1011u
#define GS__IN_OPEN     0x1200u
#define GS__IN_CLOSE    0x1201u
#define GS__IN_READ     0x1202u
#define GS__IN_STATUS   0x1204u
#define GS__IN_WAIT     0x1207u
#define GS__TM_MS       0x1302u
#define GS__TM_SLEEP    0x1304u
#define GS__AP_INFO     0x1500u

/* OODOS's blocks GS fills, as the Programmer's Guide lays them out. A pointer is 4 bytes in the LARGE model, as
 * OODOS's blocks hold one. */
struct gs__vid_info {           /* VID_INFO, 24 bytes */
    uint16_t len, flags, owner, fwver, memsize, features;
    uint32_t aperture, apsize, free;
};
#define GS__VIF_CARD 0x0001u

struct gs__vid_mode {           /* VID_MODE, its first 14 bytes */
    uint16_t len, index, count, screen, width, height, refresh;
};
#define GS__VSM_CURRENT 0xFFFFu

struct gs__vid_surface {        /* VID_ALLOC, 16 bytes */
    uint16_t len, width, height, format, flags, pitch;
    uint32_t bytes;
};

struct gs__vid_range {          /* VID_PALSET and VID_PALGET, 10 bytes */
    uint16_t len, first, count;
    const void *buf;
};

struct gs__vid_layer {          /* VID_LAYER, 20 bytes */
    uint16_t len, layer, which, flags, config, map, tile, hscroll, vscroll, palofs;
};

struct gs__vid_rect {           /* VID_WRITE and VID_READ, 18 bytes (OODOS 2.14, video interface 6) */
    uint16_t len, surf, flags, x, y, w, h;
    uint32_t buf;               /* the program's memory, a 24-bit address */
};

struct gs__vid_fload {          /* VID_FLOAD, 16 bytes */
    uint16_t len, surf, file, flags;
    uint32_t offset, length;    /* length: in, the bytes (0: to the file's end); out, the bytes loaded */
};

struct gs__fs_open {            /* FS_OPEN, 8 bytes */
    uint16_t len, mode;
    const char *path;
};
#define GS__FSO_READ 0x0001u

struct gs__fs_seek {            /* FS_SEEK, 10 bytes */
    uint16_t len, handle;
    uint32_t offset;
    uint16_t whence;            /* 0: from the start */
};

struct gs__vid_display {        /* VID_DISPLAY, 10 bytes */
    uint16_t len, which, flags, border, sprimg;
};
#define GS__VDW_BORDER 0x0002u

#define GS__VID_DRAW_SIZE 10u
#define GS__VOP_VSYNC 0x50u

#define GS__FNT_OPEN    0x0501u
#define GS__FNT_CLOSE   0x0502u
#define GS__VID_SPRITES 0x100Bu

struct gs__vid_sprites {        /* VID_SPRITES, 10 bytes */
    uint16_t len, first, count;
    const void *buf;
};

struct gs__fnt_open {           /* FNT_OPEN, 14 bytes */
    uint16_t len;
    const char *name;
    uint8_t width, height;
    uint16_t font;
    uint8_t fwidth, fheight;
    uint16_t flags;
};

/* The hardware layer: the one table through which GS reaches the card. Today every entry is OODOS's call; it is the
 * part that could later be loaded, so a program gains a new card's paths without a rebuild. */
struct gs__hw {
    unsigned (*open)(unsigned mode);
    unsigned (*close)(void);
    unsigned (*screen)(unsigned mode);
    unsigned (*alloc)(struct gs__vid_surface *b, unsigned *handle);
    unsigned (*free)(unsigned handle);
    unsigned (*map)(unsigned handle, uint32_t *addr);
    unsigned (*unmap)(unsigned handle);
    unsigned (*palset)(const struct gs__vid_range *b);
    unsigned (*palget)(const struct gs__vid_range *b);
    unsigned (*layer)(const struct gs__vid_layer *b);
    unsigned (*display)(const struct gs__vid_display *b);
    unsigned (*vsync)(void);
    /* G2's drawing (gsl.c, gsp.c). `batch` and `sync` are the seam for OODOS's batched draw call (O2, oodos issue
     * 200): 0 until OODOS has it; then gs_init fills them from OODOS's video interface, and gsl_submit sends a whole
     * list in one call, waiting or not, in place of one `draw` a command. */
    unsigned (*draw)(unsigned op, const void *args, unsigned arglen);   /* one command; back once drawn */
    unsigned (*batch)(const uint8_t *cmds, unsigned bytes, unsigned count, unsigned flags);
    unsigned (*sync)(void);                                             /* every batch sent drawn */
    unsigned (*sprites)(unsigned first, unsigned count, const void *entries);
    unsigned (*font_open)(struct gs__fnt_open *b);
    unsigned (*font_close)(unsigned font);
    /* G3's DMA (gst.c): a rectangle from or into the program's memory (VID_WRITE, VID_READ: OODOS's video interface
     * 6, caps GSC_RECT), and a surface's bytes from a file (VID_FLOAD). Each back once every byte has moved. */
    unsigned (*write)(const struct gs__vid_rect *b);
    unsigned (*read)(const struct gs__vid_rect *b);
    unsigned (*fload)(struct gs__vid_fload *b);
};
extern const struct gs__hw *gs__hw;

/* gs.c: the core's state. */
extern uint8_t gs__inited;
extern struct gs_caps gs__caps;

/* gss.c: GS's surfaces. */
unsigned gs__surf_alloc(unsigned w, unsigned h, unsigned format, unsigned flags, gss_surface **out);
void gs__surf_free_frames(void);        /* gsd_close's: the frame buffers */
void gs__surf_free_all(void);           /* gs_shutdown's: every one, the display taken back for it if need be */
void gs__surf_unmapped_all(void);       /* VID_CLOSE unmapped them all */
void gs__surf_unmap(gss_surface *s);    /* one out of the aperture */
/* A record's generation, which changes each time the record is cleared, so that a module that kept a pointer to it
 * (G2's lists and tile maps) knows the record for another surface since; GS__NO_GEN when it holds none. */
#define GS__NO_GEN 0xFFFFu
uint16_t gs__surf_gen(const gss_surface *s);
gss_surface *gs__surf_find(unsigned handle);    /* the record of a card handle, or 0 */

/* gsd.c: the display. */
extern uint8_t gs__held;
extern uint16_t gs__width, gs__height;
void gs__frames_drop(void);     /* the frame buffers freed, layer 0 off and naming nothing first */
void gs__display_reset(void);   /* gs_init's: the display's settings as they start (gsd_interval 1) */

/* gsi.c: the frame counter, the pace's wait before a flip's blank, and the input device given back. */
extern uint32_t gs__frames;
void gs__pace_wait(void);
void gs__time_reset(void);

/* gst.c: the transfers' path put back to GST_AUTO (gs_init's). */
void gs__xfer_reset(void);

/* The hooks: where a later module (G2's drawing) learns what G1 did under it, so it can drop what it kept. Each is 0
 * until that module sets it, and G1 calls only those set. Private, as all here: a program never sets one.
 *
 *   freed(s)   a surface's record is about to be cleared: freed (VID_FREE), or forgotten at gs_shutdown when the
 *              display can't be had back. `s` is still whole: its handle, size and format as they were. Called for
 *              frame buffers too (GSS_FRAME). The record may be reused by the next gss_alloc.
 *   shutdown() gs_shutdown is under way: after the input device is given back and every surface freed (each through
 *              freed()), before the display is given back and GS forgets gs_init.
 *   opened()   gsd_mode took the display afresh (VID_OPEN): both layers off and naming nothing, the palette and
 *              the sprites the card's starting ones. gs__width and gs__height are the new screen's when it runs. */
struct gs__hooks {
    void (*freed)(gss_surface *s);
    void (*shutdown)(void);
    void (*opened)(void);
};
extern struct gs__hooks gs__hooks;

#endif
