/* gs_draw.h: OOGS's private declarations for its drawing (draw lists, sprites, tiles, fonts), shared by gsl.c and
 * gsp.c. Nothing here is published: a program never names gs__ anything. The hardware layer's drawing entries are
 * gs__hw's (gs_int.h).
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_DRAW_H
#define GS_DRAW_H

#include "gs_int.h"

/* The card's draw commands (VID_DRAW's VWB_OP), and the most arguments one takes. */
#define GS__VOP_FILL    0x40u
#define GS__VOP_COPY    0x41u
#define GS__VOP_BLIT    0x42u
#define GS__VOP_LINE    0x43u
#define GS__VOP_TEXT    0x44u
#define GS__ARGS_MAX    252u
#define GS__TEXT_MAX    237u    /* DRAWTEXT's characters a command: 252 less its 15 bytes before them */
#define GS__TEXT_HEAD   15u

#define GS__VDW_SPRITES 0x0001u
#define GS__VDW_SPRIMG  0x0004u
#define GS__VDF_SPRITES 0x0001u
#define GS__VDF_FULL    0x0002u

/* gsl.c: a list's command is its operation, its arguments' length, then the arguments. */
#define GS__CMD_HEAD 2u
/* A list's flags GS keeps beside the program's: sent by a batch that may still be drawing (GSL_NOWAIT). */
#define GS__LF_INFLIGHT 0x8000u

/* The hooks G2 sets (gs_int.h's gs__hooks), each module's part: gsl.c's and gsp.c's. */
void gs__draw_hooks(void);
void gs__lists_freed(gss_surface *s);
void gs__lists_reset(void);
void gs__sprites_freed(gss_surface *s);
void gs__sprites_reset(void);
void gs__sprites_opened(void);

#endif
