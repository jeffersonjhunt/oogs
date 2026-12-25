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

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

/* The scaler's bytes made at `out`, or only counted with out 0; with `offs`, each row's first byte's offset, and the
 * RTL's after them (rows + 1 little-endian words). */
static unsigned layout(uint8_t *out, uint8_t *offs, unsigned pitch, unsigned vh, unsigned rule, unsigned row0,
                       unsigned texh, unsigned h)
{
    struct gs__gsr_gen g;
    unsigned k, s, rem, row, last = 0, n = 0, have = 0;

#define PUT(b) do { if (out) out[n] = (uint8_t)(b); ++n; } while (0)
    gs__gsr_start(&g, pitch, vh, rule, row0, texh, h);
    s = g.s;
    rem = g.rem;
    row = g.row;
    for (k = 0; k < g.rows; ++k, row += pitch) {
        if (offs)
            put16(offs + 2u * k, n);
        if (!have || s != last) {
            if (have && s == last + 1u) {
                PUT(GS__OP_INY);
            } else {
                PUT(GS__OP_LDY_IMM);
                PUT(s);
                PUT(s >> 8);
            }
            PUT(GS__OP_LDA_DLY);
            PUT(0);                     /* r0 */
            last = s;
            have = 1;
        }
        PUT(GS__OP_STA_ABSX);
        PUT(row);
        PUT(row >> 8);
        s += g.q;
        rem += g.m;
        if (rem >= h) {
            rem -= h;
            ++s;
        }
    }
    if (offs)
        put16(offs + 2u * k, n);
    PUT(GS__OP_RTL);
#undef PUT
    return n;
}

unsigned gs__gsr_gen(uint8_t *out, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                     unsigned h)
{
    return layout(out, 0, pitch, vh, rule, row0, texh, h);
}

int gs__gsr_top(unsigned vh, unsigned rule, unsigned row0, unsigned h)
{
    return (int)top_of(vh, rule, row0, h);
}

unsigned gs__gsr_rbound(unsigned vh, unsigned rule, unsigned row0, unsigned texh, unsigned h)
{
    unsigned y0, y1, r0;

    gs__gsr_rows(vh, rule, row0, h, &y0, &y1, &r0);
    return GS__RT_RF + 2u * (texh + 1u) + h + 2u * (y1 - y0 + 1u);
}

unsigned gs__gsr_rtab(uint8_t *out, unsigned pitch, unsigned vh, unsigned rule, unsigned row0, unsigned texh,
                      unsigned h)
{
    unsigned y0, y1, r0, rows, o_tex, o_off, t, r, s, rem, q, m;

    gs__gsr_rows(vh, rule, row0, h, &y0, &y1, &r0);
    rows = y1 - y0;
    o_tex = GS__RT_RF + 2u * (texh + 1u);
    o_off = o_tex + h;
    put16(out + GS__RT_R0, r0);
    put16(out + GS__RT_R1, r0 + rows);
    put16(out + GS__RT_TOP, (unsigned)gs__gsr_top(vh, rule, row0, h));
    put16(out + GS__RT_OTEX, o_tex);
    put16(out + GS__RT_OOFF, o_off);
    /* rf[t]: texel t's first row, (t h) / texh, stepped: h / texh and h % texh a texel */
    q = h / texh;
    m = h % texh;
    for (t = 0, s = 0, rem = 0; t <= texh; ++t) {
        put16(out + GS__RT_RF + 2u * t, s);
        s += q;
        rem += m;
        if (rem >= texh) {
            rem -= texh;
            ++s;
        }
    }
    /* each row's texel, (texh r + texh - 1) / h, stepped as the scalers are */
    q = texh / h;
    m = texh % h;
    s = (texh - 1u) / h;
    rem = (texh - 1u) % h;
    for (r = 0; r < h; ++r) {
        out[o_tex + r] = (uint8_t)s;
        s += q;
        rem += m;
        if (rem >= h) {
            rem -= h;
            ++s;
        }
    }
    /* the rows' code offsets, as the scaler lays them out */
    layout(0, out + o_off, pitch, vh, rule, row0, texh, h);
    return o_off + 2u * (rows + 1u);
}

void gsr_run_ref(uint8_t *dest, unsigned pitch, const uint8_t *tex, unsigned texh, unsigned h, unsigned vh, int top,
                 unsigned t0, unsigned t1, int y0, int y1)
{
    long y, r, a, b, lo = y0 < 0 ? 0 : y0 > (long)vh ? (long)vh : y0, hi = y1 < 0 ? 0 : y1 > (long)vh ? (long)vh : y1;

    if (!h || !texh || t0 >= t1 || t1 > texh)
        return;
    a = (long)((unsigned long)t0 * h / texh);       /* texel t0's first row; t1's is the run's end */
    b = (long)((unsigned long)t1 * h / texh);
    for (r = a; r < b; ++r) {
        y = (long)top + r;
        if (y < lo || y >= hi)
            continue;
        dest[(unsigned long)y * pitch] = tex[(unsigned)(((unsigned long)texh * (unsigned long)r + texh - 1u) / h)];
    }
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
