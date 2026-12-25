/* gsr_ref.c: OOGS's scaled column in C: gsr_col_ref, the pixel rule (gs/gsr.h), and the generator of the scalers
 * gsr_cols calls (gsr_gen.h). Plain C, no OODOS: the host check builds this same file.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs.h"
#include "gsr_gen.h"

/* The post's top row in the view: (rule - h) / 2, toward zero, less row0; rule 0 is the view's height. */
static long top_of(unsigned vh, unsigned rule, unsigned row0, unsigned h)
{
    long d = (long)(rule ? rule : vh) - (long)h;

    return (d >= 0 ? d / 2 : -((-d) / 2)) - (long)row0;
}

void gs__gsr_rows(unsigned vh, unsigned rule, unsigned row0, unsigned h, unsigned *y0, unsigned *y1, unsigned *r0)
{
    long top = top_of(vh, rule, row0, h), end = top + (long)h, a, b;

    a = top < 0 ? 0 : top;
    b = end > (long)vh ? (long)vh : end;
    if (b <= a) {               /* wholly above or below the view: no rows */
        *y0 = *y1 = *r0 = 0;
        return;
    }
    *y0 = (unsigned)a;
    *y1 = (unsigned)b;
    *r0 = (unsigned)(a - top);
}

unsigned gs__gsr_bound(unsigned vh, unsigned rule, unsigned row0, unsigned texh, unsigned h)
{
    unsigned y0, y1, r0, rows;

    gs__gsr_rows(vh, rule, row0, h, &y0, &y1, &r0);
    rows = y1 - y0;
    return 3u * rows + 5u * (rows < texh ? rows : texh) + 1u;
}

/* Row r of the post shows texel (texh * r + texh - 1) / h. From one row to the next the numerator grows by texh, so
 * the texel is stepped by its quotient and remainder, with one division at the first row shown. */
void gs__gsr_start(struct gs__gsr_gen *g, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                   unsigned h)
{
    unsigned y0, y1, r0;
    unsigned long num;

    gs__gsr_rows(vh, rule, row0, h, &y0, &y1, &r0);
    num = (unsigned long)texh * r0 + texh - 1u;
    g->rows = (uint16_t)(y1 - y0);
    g->s = (uint16_t)(num / h);
    g->rem = (uint16_t)(num % h);
    g->q = (uint16_t)(texh / h);
    g->m = (uint16_t)(texh % h);
    g->h = (uint16_t)h;
    g->row = (uint16_t)(y0 * pitch);
    g->pitch = (uint16_t)pitch;
}

unsigned gs__gsr_gen(uint8_t *out, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                     unsigned h)
{
    struct gs__gsr_gen g;
    unsigned k, s, rem, row, last = 0, n = 0, have = 0;

    gs__gsr_start(&g, pitch, vh, rule, row0, texh, h);
    s = g.s;
    rem = g.rem;
    row = g.row;
    for (k = 0; k < g.rows; ++k, row += pitch) {
        if (!have || s != last) {
            if (have && s == last + 1u) {
                out[n++] = GS__OP_INY;
            } else {
                out[n++] = GS__OP_LDY_IMM;
                out[n++] = (uint8_t)s;
                out[n++] = (uint8_t)(s >> 8);
            }
            out[n++] = GS__OP_LDA_DLY;
            out[n++] = 0;               /* r0 */
            last = s;
            have = 1;
        }
        out[n++] = GS__OP_STA_ABSX;
        out[n++] = (uint8_t)row;
        out[n++] = (uint8_t)(row >> 8);
        s += g.q;
        rem += g.m;
        if (rem >= h) {
            rem -= h;
            ++s;
        }
    }
    out[n++] = GS__OP_RTL;
    return n;
}

void gsr_col_ref(uint8_t *dest, unsigned pitch, const uint8_t *tex, unsigned texh, unsigned h, unsigned vh,
                 unsigned rule, unsigned row0)
{
    long top, y, end;
    unsigned long r;

    if (!h || !texh)
        return;
    top = top_of(vh, rule, row0, h);
    y = top < 0 ? 0 : top;
    end = top + (long)h;
    if (end > (long)vh)
        end = (long)vh;
    for (; y < end; ++y) {
        r = (unsigned long)(y - top);
        dest[(unsigned)y * pitch] = tex[(unsigned)(((unsigned long)texh * r + texh - 1u) / h)];
    }
}
