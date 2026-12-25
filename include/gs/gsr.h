/* gs/gsr.h: OOGS's game rendering, prefix gsr_: scaled columns. Included by gs.h.
 *
 * A scaled column is one column of a texture, stretched or shrunk to a height on the screen and centred on one row (the
 * view's middle, or a horizon the set names): the wall slice of a ray-cast game (each screen column is a wall seen at
 * some distance, its height the distance's), and the posts any 2.5D or sprite-scaling game draws a scaled picture with.
 * A program gives GS a whole list of posts at once (gsr_cols), each one or more side-by-side screen columns of the same
 * texture column and height, and GS draws them all in one call.
 *
 *     struct gsr_view v = { sizeof v };
 *     v.surf = gsd_back(); v.width = 320; v.height = 160; v.hmax = 512; v.texh = 64;
 *     gsr_open(&v, &set);                          (when the view's size changes: nothing built yet)
 *     gsr_tex_open(walls, 65536ul, &tex);          (texture columns, 64 bytes each)
 *     ... each frame: the game fills cols[0..n-1] (x, w, h, and the texture column's offset)
 *     gsr_cols(set, tex, cols, n);
 *     gsd_flip();
 *
 * **The pixel rule.** A post of height h (in screen rows) on a view `height` rows tall, from a texture column of
 * `texh` texels, is centred in a rule `rule` rows tall (the view's own height unless the set says another) of which
 * the view's row 0 is row `row0`: it starts at the view's row top = (rule - h) / 2 - row0, the division taken toward
 * zero; row r of the post (r from 0 at top) shows texel (texh * r + texh - 1) / h; and only the view's rows 0 to
 * height - 1 are written, so a post taller than the view shows its middle. With rule and row0 the view's own (0, 0),
 * top is (height - h) / 2. With texh 64 it is the classic ray-cast game's rule for walls.
 * gsr_col_ref is the rule in C. gsr_cols draws an odd h as the even height below it, 0 as 2, and one over the set's
 * hmax as hmax (each scaler is made for an even height). A post's columns outside the view's width aren't drawn.
 *
 * **The software path** (the only one today): a scaler for each even height, made the first time a post of that
 * height is drawn: straight 65816 code, no loop and no branch, one store a row and a load for each texel that shows,
 * about 5 cycles a row and 8 or 9 a texel. The list is walked in assembly, a scaler called for each column.
 * docs/rendering.md has the costs measured, the memory the scalers take, and when to use which target.
 *
 * **The card's path** (later, G5c): the card's scaled-column command (the video card's V4, oo-2 issue 42), when the
 * card has it and OODOS lists it (caps GSC2_SCOL). The same calls and records then draw by the card; gsr_path says
 * which. Until then GSC2_SCOL is never set and every call draws in software.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSR_H
#define GS_GSR_H

#include <stdint.h>
#include "../gs.h"           /* gss_surface: gs.h first, whichever a program includes */

/* A view: where the posts go, what clips them, and the scalers' shape. Exactly one target:
 *
 *   surf  a surface of the program's (the back buffer, say): GS_I8, GSS_BANK (held at a bank's start, caps
 *         GSC_BANK), the view inside it and within one of its 64 KB banks (the first, or one past it in a larger
 *         surface: a strip of a 320 x 240 or 640-wide one). GS locks it for each gsr_cols and unlocks it
 *         after (a lock the program holds stays: lock it across a frame's calls to save OODOS's VID_MAP each time).
 *   mem   a frame in the program's own memory, rows `pitch` bytes apart (x0 + width at most pitch), one byte a pixel:
 *         to be sent to a surface after (gst_upload, by DMA), or for a program's own use. Every byte of the view
 *         must lie in one 64 KB bank (a frame at a bank's start does: OODOS's MEM_ALLOC with MAF_BANK).
 *
 * The scalers are made for the view's height, the target's pitch, hmax, texh and the placement (rule, row0): a set
 * is opened again when any of them changes.
 *
 * **The placement.** rule and row0 0 centre the posts on the view's middle row. A game whose horizon isn't the view's
 * middle (a status area above it, a fixed tilt) gives rule, the height whose middle is the horizon; a game that draws
 * one view as strips (a part of it at a time, each its own set and target) gives each strip the whole view's height
 * as rule and its first row in it as row0, and the strips together draw what the whole view would. A horizon that
 * moves from frame to frame wants a set for each place: the placement is built into the scalers. */
struct gsr_view {
    uint16_t len;           /* sizeof (struct gsr_view) as the program was built */
    gss_surface *surf;      /* the target surface, or 0 */
    void *mem;              /* or the target frame in memory, with surf 0 */
    uint16_t pitch;         /* mem's row bytes; with surf, 0 or the surface's pitch */
    uint16_t x0, y0;        /* the view's top left in the target */
    uint16_t width, height; /* the view: 1-4,096 each; a post's columns past the width and rows past the height
                             * aren't drawn */
    uint16_t hmax;          /* the tallest scaler, even, 2-512: a taller post is drawn as hmax */
    uint16_t texh;          /* the texels in a texture column, 1-256 (64 for 64 x 64 wall textures) */
    /* From here the record may be left out (len short of it): as 0. */
    uint16_t rule;          /* the height the posts are centred in, 0-8,192: 0 the view's height */
    uint16_t row0;          /* the view's row 0 in it, 0-8,191 */
};
typedef struct gsr_set gsr_set;         /* GS's: the scalers for one view */

/* A set of scalers for view `v`: *out GS's record of it. Nothing is made yet: each height's scaler is made when a
 * post of that height is first drawn. GS keeps 8 sets at most. Errors: GS_E_INIT, GS_E_BADARG (v->len short, both
 * targets or none, the surface not GS's, not GS_I8 or not GSS_BANK, the view outside the target or not within one
 * bank, hmax odd or out of range, texh out of range), GS_E_FULL (8 sets open), GS_E_NOMEM (the set's table of
 * scalers, 1 KB at most, from OODOS's MEM_ALLOC). */
unsigned gsr_open(const struct gsr_view *v, gsr_set **out);

/* Close a set: every scaler made for it freed (OODOS's MEM_FREE). The record is gone after, and GS reuses it for a
 * later gsr_open: drop the pointer. gs_shutdown closes every set. Errors: GS_E_INIT, GS_E_BADARG (not an open set). */
unsigned gsr_close(gsr_set *s);

/* What a set holds now. */
struct gsr_info {
    uint16_t len;           /* in: the room; out: the bytes filled */
    uint16_t heights;       /* the scalers made: one for each even height drawn so far */
    uint32_t code;          /* their bytes of code */
    uint32_t memory;        /* the bytes the set holds from OODOS: its table and its blocks of code */
    uint16_t blocks;        /* those blocks (MEM_ALLOC's), the table among them */
    uint16_t posts;         /* the posts the last gsr_cols on the set drew (walked, those wholly clipped among them):
                             * n after a success; after an error, the posts before the one refused */
};
unsigned gsr_info(const gsr_set *s, struct gsr_info *i);

/* ---- textures ---------------------------------------------------------------------------------------------- */

/* Textures: `bytes` (1 to 16 MB) of texels in the program's memory, one byte each, across as many banks as they take.
 * A texture column is texh bytes in a row, its top texel first, named by its offset from `ram`: so a 64 x 64 wall
 * texture stored column by column is 64 columns at offsets 0, 64, 128 ..., and a bank of 64 KB holds 1,024 such
 * columns. One column must lie in one bank: with a texture at a bank's start, (offset & $FFFF) + texh at most
 * $10000, which columns of a height dividing 65,536 always keep. *out GS's record (32 at most). GS reads the texels
 * when it draws: they may change between calls. Errors: GS_E_INIT, GS_E_BADARG (ram 0, bytes 0, the texture past
 * the 24-bit address space), GS_E_FULL. */
typedef struct gsr_tex gsr_tex;
unsigned gsr_tex_open(const void *ram, uint32_t bytes, gsr_tex **out);
/* Errors: GS_E_INIT, GS_E_BADARG (not an open texture). The record is reused after, as a set's is. */
unsigned gsr_tex_close(gsr_tex *t);

/* ---- posts ------------------------------------------------------------------------------------------------- */

/* A post: w side-by-side screen columns from x (the view's column; may be negative: what lies left of the view
 * isn't drawn), each texture column `tex` (its offset in the texture) scaled to h rows. 10 bytes. */
struct gsr_col {
    int16_t x;
    uint16_t w;             /* 0: nothing drawn */
    uint16_t h;             /* in screen rows: odd drawn as the even below, 0 as 2, over hmax as hmax */
    uint32_t tex;           /* the texture column's offset in the texture: tex + texh at most its bytes, and the column
                             * in one bank */
};

/* Draw posts c[0] to c[n - 1] of texture `t` into set `s`'s view, in order (a later post over an earlier one). n 0
 * draws nothing. A post's scaler is made first if its height has none yet (docs/rendering.md has the cost).
 *
 * Errors: GS_E_INIT; GS_E_BADARG (s or t not open, c 0 with n over 0, a post's texture column past the texture or
 * across a bank: the posts before it are drawn, none after); GS_E_STATE (the set's surface freed since gsr_open, or no
 * display held: gss_lock's); GS_E_NOMEM, GS_E_FULL (a scaler couldn't be made: OODOS's MEM_ALLOC; the posts before are
 * drawn); GS_E_UNSUPP (gsr_path GSR_CARD: no card path yet); gss_lock's others. */
unsigned gsr_cols(gsr_set *s, const gsr_tex *t, const struct gsr_col *c, unsigned n);

/* The path for every gsr_cols after it, until gs_shutdown (gs_init starts at GSR_AUTO), as gst_path is for
 * transfers. Errors: GS_E_INIT, GS_E_BADARG (another value), GS_E_UNSUPP (GSR_CARD without caps GSC2_SCOL: today,
 * always; the path is unchanged). */
#define GSR_AUTO  0u    /* the card where it can (caps GSC2_SCOL, a surface target), else software */
#define GSR_SOFT  1u    /* software always */
#define GSR_CARD  2u    /* the card always: a frame in memory is then GS_E_UNSUPP */
unsigned gsr_path(unsigned path);

/* The reference: one column of height h (any, 1 or more; 0 draws nothing), by the pixel rule above, into the view
 * whose row 0 of this column is at `dest`, rows `pitch` bytes apart, `vh` rows tall, placed by `rule` (0: vh) and
 * `row0` as a set's view is, from the texture column at `tex`, `texh` texels. Plain C, slow (hundreds of cycles a
 * pixel): the rule's statement, the tests' oracle, and the card's command's. It doesn't take h to an even height:
 * gsr_cols does that first. */
void gsr_col_ref(uint8_t *dest, unsigned pitch, const uint8_t *tex, unsigned texh, unsigned h, unsigned vh,
                 unsigned rule, unsigned row0);

#endif
