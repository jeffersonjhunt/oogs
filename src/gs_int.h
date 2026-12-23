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
#define GS__VID_MODE    0x100Eu
#define GS__VID_SCREEN  0x100Fu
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

struct gs__vid_display {        /* VID_DISPLAY, 10 bytes */
    uint16_t len, which, flags, border, sprimg;
};
#define GS__VDW_BORDER 0x0002u

#define GS__VID_DRAW_SIZE 10u
#define GS__VOP_VSYNC 0x50u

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
};
extern const struct gs__hw *gs__hw;

/* gs.c: the core's state. */
extern uint8_t gs__inited;
extern struct gs_caps gs__caps;

/* gss.c: GS's surfaces. */
unsigned gs__surf_alloc(unsigned w, unsigned h, unsigned format, unsigned flags, gss_surface **out);
void gs__surf_free_frames(void);        /* gsd_close's: the frame buffers */
void gs__surf_free_all(void);           /* gs_shutdown's: every one */
void gs__surf_unmapped_all(void);       /* VID_CLOSE unmapped them all */
void gs__surf_unmap(gss_surface *s);    /* one out of the aperture */

/* gsd.c: the display. */
extern uint8_t gs__held;
extern uint16_t gs__width, gs__height;

/* gsi.c: the frame counter, the pace's wait before a flip's blank, and the input device given back. */
extern uint32_t gs__frames;
void gs__pace_wait(void);
void gs__time_reset(void);

#endif
