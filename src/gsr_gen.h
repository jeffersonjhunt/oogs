/* gsr_gen.h: OOGS's scaler generator (gsr_ref.c), private. Plain C with no OODOS in it, so the host check
 * (test/host) builds the same file and runs the code it makes in a model of the 65816.
 *
 * A scaler is the code for one height h, for a view `vh` rows tall at `pitch` bytes a row, placed by `rule` (0: vh) and
 * `row0`, from texture columns of `texh` texels. It is called with the 65816 native, A 8 bits, X and Y 16, DBR the
 * view's bank, X the view's row 0 offset for the column, and the direct page's r0 ($00-$02) the texture column's 24-bit
 * address. It is straight code:
 *
 *     LDY #s        (A0 lo hi)    the texel, at the first row and wherever it isn't the last one's next
 *     INY           (C8)          the texel when it is the last one's next
 *     LDA [r0],Y    (B7 00)       once for each texel that shows
 *     STA row,X     (9D lo hi)    once for each row of the view the post covers: row = the view's row * pitch
 *     ...
 *     RTL           (6B)
 *
 * It changes A and Y, keeps X. Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GSR_GEN_H
#define GSR_GEN_H

#include <stdint.h>

#define GS__OP_LDY_IMM  0xA0u
#define GS__OP_INY      0xC8u
#define GS__OP_LDA_DLY  0xB7u   /* LDA [dp],Y */
#define GS__OP_STA_ABSX 0x9Du
#define GS__OP_RTL      0x6Bu

/* The rows of the view (vh rows, placed by rule and row0: gs/gsr.h) a post of height h covers, [*y0, *y1) (none,
 * *y1 = *y0, when it lies wholly above or below the view), and *r0 the post's own row at *y0. */
void gs__gsr_rows(unsigned vh, unsigned rule, unsigned row0, unsigned h, unsigned *y0, unsigned *y1, unsigned *r0);

/* The most bytes the scaler for h can take: 3 a row, 5 a texel shown, 1 for the RTL. */
unsigned gs__gsr_bound(unsigned vh, unsigned rule, unsigned row0, unsigned texh, unsigned h);

/* A scaler's making, from its first row shown: the rows it stores, the texel there (s) and the remainder of its
 * division (rem), the step from one row's texel to the next (q, and m added to rem), h, and the first row's operand
 * (row) and the pitch added to it each row. */
struct gs__gsr_gen {
    uint16_t rows, s, rem, q, m, h, row, pitch;
};
void gs__gsr_start(struct gs__gsr_gen *g, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                   unsigned h);

/* The scaler for h made at `out` (gs__gsr_bound's bytes of room): its bytes. In C, for the host check and as the
 * statement of what the library's own maker, gs__gsr_emit (gsr_col.s, the same bytes from the same start, some ten
 * times faster), makes. */
unsigned gs__gsr_gen(uint8_t *out, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                     unsigned h);
unsigned gs__gsr_emit(uint8_t *out, const struct gs__gsr_gen *g);

/* The post's top row in the view at the set's placement: (rule - h) / 2 - row0, toward zero (rule 0: vh). */
int gs__gsr_top(unsigned vh, unsigned rule, unsigned row0, unsigned h);

/* A run table: what the run walk (gsr_col.s, gs__gsr_rwalk) needs of the scaler for h to enter it part way and leave
 * it at a patched RTL, made the first time a run of that height is drawn. Little-endian words:
 *
 *     R0    the scaler's first post row (the set's placement's first row in the view); R1 the row after its last
 *     TOP   the post's top row in the view at the set's placement (gs__gsr_top)
 *     OTEX  the offset of tex[], the texel of each of the post's rows 0 to h - 1, a byte each
 *     OOFF  the offset of off[], each of the scaler's rows R0 to R1 - 1: the offset of its first byte in the scaler,
 *           a word each, and at R1 the RTL's (the store of row r is the 3 bytes before off[r + 1 - R0])
 *     RF    rf[0..texh]: texel t's first row, (t h) / texh (rf[texh] = h), a word each
 */
#define GS__RT_R0   0u
#define GS__RT_R1   2u
#define GS__RT_TOP  4u
#define GS__RT_OTEX 6u
#define GS__RT_OOFF 8u
#define GS__RT_RF   10u
unsigned gs__gsr_rbound(unsigned vh, unsigned rule, unsigned row0, unsigned texh, unsigned h);
unsigned gs__gsr_rtab(uint8_t *out, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                      unsigned h);

#endif
