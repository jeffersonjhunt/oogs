/* gs/gsl.h: OOGS's draw lists, prefix gsl_. Included by gs.h.
 *
 * A draw list holds the card's draw commands (fills, copies, blits, lines, text and a wait for the vertical blank)
 * for one submit: a program queues a frame's drawing, then sends it at once. The card draws it; GS doesn't touch a
 * pixel. Each command draws into the list's target, a surface (gsl_begin, gsl_target): the back buffer, or any
 * surface of the program's.
 *
 *     gsl_begin(gsd_back());
 *     gsl_clear(0);
 *     gsl_keyed(walls, &r, 40, 20, 255);        (a picture with entry 255 see-through)
 *     gsl_text(8, 184, 0, 15, 0, GSL_TRANSP, "SCORE");
 *     gsl_submit(GSL_WAIT);
 *     gsd_flip();
 *
 * How a list goes to the card on today's OODOS (2.14): one command at a time by VID_DRAW, which comes back when the
 * card has done it, so gsl_submit always returns with the list drawn and GSL_NOWAIT changes nothing yet. When OODOS
 * has its batched draw call (O2, oodos issue 200, OODOS 2.16), GS's caps choose it: the whole list goes in one call,
 * and GSL_NOWAIT returns before the card has drawn it (gsl_wait then waits). The card may read the list's buffer
 * until then, so GS waits for it itself before the list is changed: gsl_begin, a queue call, gsl_init or
 * gsl_select on a list still being drawn waits first. A program written now gains it by relinking, with no change.
 *
 * GS's own list (1,024 bytes, some 70 fills) is the one used unless a program gives its own (gsl_init, gsl_select).
 * A list that fills is sent and emptied by the queue call that found it full, and goes on (GSL_KEEP's doesn't).
 *
 * Coordinates are signed: a fill, copy or blit is clipped to its surfaces by GS (a negative x draws what lies right
 * of the edge), a line and text by the card. A pixel value is the target's format's: its low bits for I1, I4 and
 * I8, the $0RGB word for RGB444.
 *
 * Surfaces and the aperture: the card takes a surface a command names back from the aperture (gss.h), so no surface
 * a list names may be locked when the list is sent. A queue call refuses a locked surface (GS_E_STATE), and so does
 * the send (gsl_submit, or a queue call that sends a full list): it checks every surface the list names first, and
 * sends nothing if one is locked or freed. A program that locked one after queuing unlocks it (every lock) before
 * the submit.
 *
 * Surfaces freed: a list's target is GS's record of it, and a target freed (or gs_shutdown) leaves the list
 * without one: the queue calls refuse (GS_E_STATE) until gsl_begin or gsl_target names another. A list's commands
 * name surfaces by the card's handles: a GSL_KEEP list that names a surface freed since is refused when sent, and is
 * built again (gsl_begin) after any surface it names is freed, as a later surface may be given the same handle.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSL_H
#define GS_GSL_H

#include <stdint.h>
#include "../gs.h"           /* gs_rect, gss_surface: gs.h first, whichever a program includes */

struct gsp_font;                /* gs/gsp.h's */

/* A draw list of the program's own: gsl_init fills it; read its fields, never write them. */
struct gsl_list {
    uint16_t len;      /* in: the record's room (sizeof), set before gsl_init; out: the bytes it filled */
    uint16_t size;     /* the buffer's bytes */
    uint16_t used;     /* the bytes queued */
    uint16_t count;    /* the commands queued */
    uint16_t flags;    /* GSL_KEEP */
    uint16_t error;    /* the first error since gsl_begin (a queue call's or a send's); gsl_submit returns it */
    gss_surface *target; /* where the commands draw */
    uint8_t *buf;      /* the commands, in the card's form: an operation byte, its arguments' length, the arguments */
    uint16_t gen;      /* GS's: which surface `target` is (a record reused is another surface) */
};

#define GSL_MIN      26u     /* the smallest list: room for the largest command but text, a blit */

/* gsl_init's flags */
#define GSL_KEEP     0x0001u /* the commands stay after gsl_submit, to be sent again (a screen built once); a queue
                              * call that finds the list full is refused (GS_E_FULL) rather than sending it */

/* gsl_submit's flags */
#define GSL_WAIT     0x0000u /* return when the card has drawn the list */
#define GSL_NOWAIT   0x0001u /* return once the list is sent (with OODOS's batched call; until then as GSL_WAIT) */

/* gsl_blit's flags: the card's BLIT */
#define GSL_COPY     0x00u   /* the source's pixel */
#define GSL_AND      0x01u   /* combined with the destination's, bit by bit */
#define GSL_OR       0x02u
#define GSL_XOR      0x03u
#define GSL_KEY      0x04u   /* a source pixel equal to `key` leaves the destination's alone (with GSL_EXPAND: a 0) */
#define GSL_EXPAND   0x08u   /* an I1 source drawn into any format: its 1s in `fg`, its 0s in `bg` */

/* gsl_text's flags: the card's DRAWTEXT */
#define GSL_TRANSP   0x01u   /* the background not drawn */

/* A list of the program's own, in `buf` (`size` bytes, GSL_MIN at least, within one bank), empty, with no target
 * until gsl_begin. `l->len` is set first to the record's room, sizeof(struct gsl_list) or more: GS fills that much
 * of it and sets len to the bytes filled. Errors: GS_E_BADARG. */
unsigned gsl_init(struct gsl_list *l, void *buf, unsigned size, unsigned flags);

/* The list the queue calls add to and gsl_submit sends: `l` (made by gsl_init), or 0 for GS's own. */
unsigned gsl_select(struct gsl_list *l);

/* The list selected now (GS's own record when it is GS's). */
struct gsl_list *gsl_current(void);

/* Empty the selected list and set its target: `s`, or 0 for the back buffer (gsd_back). Errors: GS_E_INIT,
 * GS_E_STATE (no display, or 0 with no buffers). */
unsigned gsl_begin(gss_surface *s);

/* The target for the commands queued after it, in the same list. */
unsigned gsl_target(gss_surface *s);

/* ---- what a list holds: each returns 0, or the error (also kept for gsl_submit) -------------------------------- */

/* A rectangle filled with `value`. */
unsigned gsl_fill(int x, int y, unsigned w, unsigned h, unsigned value);

/* The whole target filled with `value`. */
unsigned gsl_clear(unsigned value);

/* A rectangle's outline, one pixel wide, in `value`. */
unsigned gsl_rect(int x, int y, unsigned w, unsigned h, unsigned value);

/* A line from (x0, y0) to (x1, y1), both ends drawn. */
unsigned gsl_line(int x0, int y0, int x1, int y1, unsigned value);

/* Rectangle `r` of surface `src` copied to (x, y) of the target, both of one format. `src` may be the target: an
 * overlap copies as if through a buffer. */
unsigned gsl_copy(gss_surface *src, const struct gs_rect *r, int x, int y);

/* The same through the card's BLIT: `flags` an operation (GSL_COPY ... GSL_XOR), with GSL_KEY and GSL_EXPAND;
 * `key` the source's see-through value with GSL_KEY; `fg` and `bg` the values an I1 source's 1s and 0s become with
 * GSL_EXPAND. */
unsigned gsl_blit(gss_surface *src, const struct gs_rect *r, int x, int y, unsigned flags, unsigned key,
                  unsigned fg, unsigned bg);

/* A picture with a see-through value: gsl_blit with GSL_KEY. */
unsigned gsl_keyed(gss_surface *src, const struct gs_rect *r, int x, int y, unsigned key);

/* Text: the characters of `s` (0-ended, code page 437) from (x, y), its top left, in `font` (0: the console's font,
 * 8 x 16), each 8 pixels on from the last, in `fg` on `bg` (flags GSL_TRANSP: no background). No wrap; what falls
 * off the target isn't drawn. A string of any length is sent as the card takes it, 237 characters a command at most
 * (fewer in a list smaller than 254 bytes). */
unsigned gsl_text(int x, int y, const struct gsp_font *font, unsigned fg, unsigned bg, unsigned flags,
                  const char *s);

/* The same for `n` characters, which may hold a 0. */
unsigned gsl_textn(int x, int y, const struct gsp_font *font, unsigned fg, unsigned bg, unsigned flags,
                   const char *s, unsigned n);

/* A wait for the start of the next vertical blank: the commands after it are drawn after it (the card's VSYNC). */
unsigned gsl_vsync(void);

/* ---- sending -------------------------------------------------------------------------------------------------- */

/* Send the selected list: every command in order (GSL_WAIT or GSL_NOWAIT). It is emptied after, its target kept,
 * unless it was made with GSL_KEEP. Returns the list's first error: a queue call's, or the card's refusal of a
 * command, where the sending stops (the commands before it are drawn). The list's error is cleared after. Errors:
 * GS_E_INIT, GS_E_STATE (no display; a surface the list names locked or freed: nothing sent), GS_E_UNSUPP (no draw
 * commands on the card: caps GSC_DRAW), OODOS's. */
unsigned gsl_submit(unsigned flags);

/* Wait until the card has drawn every list sent. With today's OODOS a list is drawn by the time gsl_submit returns,
 * so this returns at once. */
unsigned gsl_wait(void);

#endif
