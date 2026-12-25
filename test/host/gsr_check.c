/* gsr_check.c: the host check of G5a's scaled column (make test-host): gsr_col_ref against the pixel rule stated
 * apart from it, and every scaler gs__gsr_gen makes, run in a model of its five instructions, against gsr_col_ref.
 * Both are src/gsr_ref.c, the same file the library builds.
 *
 * For every view height, pitch, texture height and placement (rule, row0) below, and every even height from 2 to
 * 512:
 *   - the scaler's bytes are only the five instructions, and no more than gs__gsr_bound;
 *   - run in the model, it stores only into the view's rows of its own column (a sentinel all round: rows above and
 *     below the view, the columns beside), and its bytes equal gsr_col_ref's, which equal the rule's, with every
 *     texel distinct so a wrong texel shows, and the texel each row was given the rule's by its index too (so texh
 *     256, whose texels 0 and 255 share a byte, is checked as closely);
 *   - it reads only texels 0 to texh - 1, and stores once to each row it covers, as many as the rule says.
 * And gsr_col_ref against the rule for every height from 1 to 1,100, odd ones too.
 *
 * G5b's runs, at most of those shapes: for every even height, the run table gs__gsr_rtab makes (no more than
 * gs__gsr_rbound), and runs at many tops (the set's, near it, above the view, below it, partly off both edges) and
 * texel ranges (whole, one texel, the first, the last, a middle third), each drawn by a model of the run walk (the
 * scaler entered at the run's first row's store with Y and A loaded, left at an RTL patched in at the row after its
 * last, its stores moved to the run's rows; or the plain way, a row at a time) and by gsr_run_ref, both against the
 * rule for runs stated apart, the texel indices too; and a post drawn as two runs that meet is the whole post.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gs.h"
#include "gsr_gen.h"

#define SENT 0u                 /* the background: no texel is 0 */
#define COL 3u                  /* the column the post is drawn in */
#define MAXH 512u

static unsigned fails, checks;
static unsigned long pixels;

static unsigned c_rule, c_row0;       /* the placement being checked */

static void fail(const char *what, unsigned vh, unsigned pitch, unsigned texh, unsigned h)
{
    if (++fails <= 20)
        printf("FAIL %s: vh %u pitch %u texh %u h %u rule %u row0 %u\n", what, vh, pitch, texh, h, c_rule, c_row0);
}

/* The rule, stated apart from gsr_ref.c: the top (rule - h) / 2 toward zero less row0 (rule 0: vh), row r texel
 * (texh r + texh - 1) / h, rows 0 to vh - 1 alone; `idx` (may be 0) each row's texel index. *rows the rows written. */
static void rule(uint8_t *frame, uint16_t *idx, unsigned pitch, const uint8_t *tex, unsigned texh, unsigned h,
                 unsigned vh, unsigned *rows)
{
    long top = ((long)(c_rule ? c_rule : vh) - (long)h) / 2 - (long)c_row0;   /* C99's division is toward zero */
    unsigned long r, t;
    long y;

    *rows = 0;
    for (r = 0; r < h; ++r) {
        y = top + (long)r;
        if (y < 0 || y >= (long)vh)
            continue;
        t = (texh * r + texh - 1) / h;
        frame[(unsigned long)y * pitch] = tex[t];
        if (idx)
            idx[(unsigned long)y * pitch] = (uint16_t)t;
        ++*rows;
    }
}

/* The scaler `code` run in the model: A 8 bits, X the column's row 0 in `frame` (the view's row 0 at frame + base),
 * the texture column at `tex`. 0 if it did only what a scaler may. */
static int run(const uint8_t *code, unsigned len, uint8_t *frame, uint16_t *idx, unsigned long frame_len,
               unsigned base, unsigned pitch, unsigned vh, const uint8_t *tex, unsigned texh, unsigned *stores,
               unsigned *loads)
{
    unsigned pc = 0, y = 0, a = 0, have_a = 0, op, ty = 0;
    unsigned long at;
    const unsigned x = base + COL;

    *stores = *loads = 0;
    while (pc < len) {
        switch (code[pc]) {
        case GS__OP_LDY_IMM:
            if (pc + 3 > len)
                return 1;
            y = code[pc + 1] | (unsigned)code[pc + 2] << 8;
            pc += 3;
            break;
        case GS__OP_INY:
            y = (y + 1u) & 0xFFFFu;
            pc += 1;
            break;
        case GS__OP_LDA_DLY:
            if (pc + 2 > len || code[pc + 1] != 0 || y >= texh)
                return 2;
            a = tex[y];
            ty = y;
            have_a = 1;
            ++*loads;
            pc += 2;
            break;
        case GS__OP_STA_ABSX:
            if (pc + 3 > len || !have_a)
                return 3;
            op = code[pc + 1] | (unsigned)code[pc + 2] << 8;
            if (op % pitch || op / pitch >= vh)
                return 4;               /* not a row of the view */
            at = (unsigned long)op + x;
            if (at > 0xFFFFul || at >= frame_len)
                return 5;               /* past the bank */
            frame[at] = (uint8_t)a;
            idx[at] = (uint16_t)ty;
            ++*stores;
            pc += 3;
            break;
        case GS__OP_RTL:
            return pc + 1 == len ? 0 : 6;
        default:
            return 7;
        }
    }
    return 8;                           /* no RTL */
}

/* Texel t of the column: distinct for every t below 255 (4 and 255 have no common factor), never 0. (At texh 256,
 * texels 0 and 255 share a byte: the index check covers it.) */
static void texture(uint8_t *tex, unsigned texh, unsigned c)
{
    unsigned t;

    for (t = 0; t < texh; ++t)
        tex[t] = (uint8_t)(1u + (4u * t + 7u * c) % 255u);
}

static void one(unsigned vh, unsigned pitch, unsigned texh)
{
    static uint8_t code[4096], tex[256], want[70000], got[70000], ref[70000];
    static uint16_t want_idx[70000], got_idx[70000];
    const unsigned base = pitch;        /* a row of sentinel above the view, and one below */
    const unsigned long frame_len = (unsigned long)(vh + 2u) * pitch;
    unsigned h, len, bound, rows, stores, loads, y0, y1, r0, e, drawn_any = 0;

    texture(tex, texh, vh + pitch);
    for (h = 2; h <= MAXH; h += 2) {
        ++checks;
        bound = gs__gsr_bound(vh, c_rule, c_row0, texh, h);
        if (bound > sizeof code) {
            fail("bound past the buffer", vh, pitch, texh, h);
            continue;
        }
        memset(code, 0xEA, sizeof code);
        len = gs__gsr_gen(code, pitch, vh, c_rule, c_row0, texh, h);
        if (len > bound)
            fail("longer than its bound", vh, pitch, texh, h);

        memset(want, SENT, frame_len);
        memset(got, SENT, frame_len);
        memset(ref, SENT, frame_len);
        memset(want_idx, 0xFF, frame_len * 2u);
        memset(got_idx, 0xFF, frame_len * 2u);
        rule(want + base + COL, want_idx + base + COL, pitch, tex, texh, h, vh, &rows);
        gsr_col_ref(ref + base + COL, pitch, tex, texh, h, vh, c_rule, c_row0);
        e = (unsigned)run(code, len, got, got_idx, frame_len, base, pitch, vh, tex, texh, &stores, &loads);
        if (e) {
            printf("  model stop %u\n", e);
            fail("the model", vh, pitch, texh, h);
            continue;
        }
        gs__gsr_rows(vh, c_rule, c_row0, h, &y0, &y1, &r0);
        if (rows != y1 - y0 || stores != rows)
            fail("rows stored", vh, pitch, texh, h);
        if (loads > rows || loads > texh)
            fail("loads", vh, pitch, texh, h);
        if (memcmp(want, ref, frame_len))
            fail("gsr_col_ref against the rule", vh, pitch, texh, h);
        if (memcmp(want, got, frame_len))
            fail("the scaler against the rule", vh, pitch, texh, h);
        if (memcmp(want_idx, got_idx, frame_len * 2u))
            fail("the scaler's texel indices against the rule's", vh, pitch, texh, h);
        pixels += rows;
        drawn_any |= rows != 0;
    }

    /* gsr_col_ref for any height, odd ones and past 512 too */
    for (h = 1; h <= 1100; ++h) {
        ++checks;
        memset(want, SENT, frame_len);
        memset(ref, SENT, frame_len);
        rule(want + base + COL, 0, pitch, tex, texh, h, vh, &rows);
        gsr_col_ref(ref + base + COL, pitch, tex, texh, h, vh, c_rule, c_row0);
        if (memcmp(want, ref, frame_len))
            fail("gsr_col_ref against the rule, any height", vh, pitch, texh, h);
    }
    if (!drawn_any)
        fail("no height drew anything", vh, pitch, texh, 0);
}

/* ---- runs ------------------------------------------------------------------------------------------------- */

static unsigned rd16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

/* The rule for a run, stated apart: rows floor(t0 h / texh) to floor(t1 h / texh) - 1 of the post, at the view's rows
 * top + r, those in the view alone, row r texel (texh r + texh - 1) / h. col[] the column's view rows. */
static void run_rule(uint8_t *col, uint16_t *idx, const uint8_t *tex, unsigned texh, unsigned h, unsigned vh, long top,
                     unsigned t0, unsigned t1, long y0, long y1)
{
    unsigned long r, a = (unsigned long)t0 * h / texh, b = (unsigned long)t1 * h / texh, t;
    long y;

    if (y0 < 0)
        y0 = 0;
    if (y1 > (long)vh)
        y1 = (long)vh;
    for (r = a; r < b; ++r) {
        y = top + (long)r;
        if (y < y0 || y >= y1)
            continue;
        t = ((unsigned long)texh * r + texh - 1u) / h;
        col[y] = tex[t];
        if (idx)
            idx[y] = (uint16_t)t;
    }
}

/* The scaler for rows [ma, mb) of the run, entered at row ma's store and left at an RTL at row mb (patched unless mb
 * is R1, where the scaler's own is), its stores moved by x to the run's rows. 0, or what went wrong. */
static int through(const uint8_t *code, unsigned len, const uint8_t *rt, unsigned pitch, unsigned vh,
                   const uint8_t *tex, unsigned texh, long top, long ma, long mb, uint8_t *col, uint16_t *idx)
{
    static uint8_t patched[4096];
    long r0 = (long)rd16(rt + GS__RT_R0), r1 = (long)rd16(rt + GS__RT_R1);
    long ts = (long)(int16_t)rd16(rt + GS__RT_TOP), x, at;
    const uint8_t *otex = rt + rd16(rt + GS__RT_OTEX), *off = rt + rd16(rt + GS__RT_OOFF);
    unsigned pc, pat, y, acc, ty, op;

    x = (top + ma) * (long)pitch - (ma + ts) * (long)pitch;    /* vrow[top + ma] - vrow[ma + the set's top] */
    pc = rd16(off + 2u * (unsigned)(ma + 1 - r0)) - 3u;
    pat = rd16(off + 2u * (unsigned)(mb - r0));
    if (pat >= len || pc >= pat)
        return 11;
    memcpy(patched, code, len);
    if (mb != r1)
        patched[pat] = GS__OP_RTL;
    else if (patched[pat] != GS__OP_RTL)
        return 10;                      /* row R1's byte is the scaler's own RTL */
    y = otex[ma];
    if (y >= texh)
        return 12;
    acc = tex[y];
    ty = y;
    for (;;) {
        if (pc >= len)
            return 13;
        switch (patched[pc]) {
        case GS__OP_LDY_IMM:
            y = patched[pc + 1] | (unsigned)patched[pc + 2] << 8;
            pc += 3;
            break;
        case GS__OP_INY:
            y = (y + 1u) & 0xFFFFu;
            pc += 1;
            break;
        case GS__OP_LDA_DLY:
            if (y >= texh)
                return 14;
            acc = tex[y];
            ty = y;
            pc += 2;
            break;
        case GS__OP_STA_ABSX:
            op = patched[pc + 1] | (unsigned)patched[pc + 2] << 8;
            at = (long)op + x;
            if (at < 0 || at % (long)pitch || at / (long)pitch >= (long)vh)
                return 15;              /* not a row of the view */
            col[at / (long)pitch] = (uint8_t)acc;
            idx[at / (long)pitch] = (uint16_t)ty;
            pc += 3;
            break;
        case GS__OP_RTL:
            return pc == pat ? 0 : 16;  /* left at the patched RTL, not before */
        default:
            return 17;
        }
    }
}

/* The run walk's way with one run (gsr_col.s's rwalk, for one column), in C: the run's rows clipped to the view's
 * y0..y1, those among the scaler's (R0 to R1) through it and the rest the plain way. 0, or what went wrong; *fast and
 * *plain 1 if any rows went each way. */
static int run_walk(const uint8_t *code, unsigned len, const uint8_t *rt, unsigned h, unsigned vh, unsigned pitch,
                    const uint8_t *tex, unsigned texh, long top, unsigned t0, unsigned t1, long y0, long y1,
                    uint8_t *col, uint16_t *idx, int *fast, int *plain)
{
    long a = (long)rd16(rt + GS__RT_RF + 2u * t0), b = (long)rd16(rt + GS__RT_RF + 2u * t1);
    long r0 = (long)rd16(rt + GS__RT_R0), r1 = (long)rd16(rt + GS__RT_R1), r, ma, mb;
    const uint8_t *otex = rt + rd16(rt + GS__RT_OTEX);
    unsigned y;
    int e;

    *fast = *plain = 0;
    if (rd16(rt + GS__RT_RF + 2u * texh) != h || rd16(rt + GS__RT_RF) != 0)
        return 19;                      /* rf[] runs from the post's first row to its end */
    y0 = y0 < 0 ? 0 : y0 > (long)vh ? (long)vh : y0;
    y1 = y1 < 0 ? 0 : y1 > (long)vh ? (long)vh : y1;
    if (y0 - top > a)
        a = y0 - top;
    if (y1 - top < b)
        b = y1 - top;
    if (a >= b)
        return 0;
    ma = a > r0 ? a : r0;
    mb = b < r1 ? b : r1;
    if (ma < mb) {
        *fast = 1;
        e = through(code, len, rt, pitch, vh, tex, texh, top, ma, mb, col, idx);
        if (e)
            return e;
    }
    for (r = a; r < b; ++r) {           /* the plain way: the rows not through the scaler */
        if (ma < mb && r >= ma && r < mb)
            continue;
        *plain = 1;
        y = otex[r];
        if (y >= texh)
            return 18;
        col[top + r] = tex[y];
        idx[top + r] = (uint16_t)y;
    }
    return 0;
}

static unsigned long runs_fast, runs_plain, runs_split;

static void runs(unsigned vh, unsigned pitch, unsigned texh)
{
    static uint8_t code[4096], rt[8192], tex[256], want[4200], got[4200], ref[4200];
    static uint16_t want_idx[4200], got_idx[4200];
    unsigned h, len, rlen, bound, i, j, c, t0, t1, k;
    long ts, top, tops[13], y0, y1;
    int e, fast, plain;

    texture(tex, texh, vh + pitch + 1u);
    for (h = 2; h <= MAXH; h += 2) {
        ++checks;
        len = gs__gsr_gen(code, pitch, vh, c_rule, c_row0, texh, h);
        bound = gs__gsr_rbound(vh, c_rule, c_row0, texh, h);
        if (bound > sizeof rt) {
            fail("run table bound past the buffer", vh, pitch, texh, h);
            continue;
        }
        memset(rt, 0xEE, sizeof rt);
        rlen = gs__gsr_rtab(rt, pitch, vh, c_rule, c_row0, texh, h);
        if (rlen > bound)
            fail("run table longer than its bound", vh, pitch, texh, h);
        ts = gs__gsr_top(vh, c_rule, c_row0, h);
        tops[0] = ts;
        tops[1] = ts - 1;
        tops[2] = ts + 1;
        tops[3] = ts - 7;
        tops[4] = ts + 13;
        tops[5] = -(long)h + 1;
        tops[6] = -(long)h / 2;
        tops[7] = 0;
        tops[8] = (long)vh / 2;
        tops[9] = (long)vh - 1;
        tops[10] = (long)vh;
        tops[11] = -(long)h;
        tops[12] = (long)vh - (long)h;
        for (i = 0; i < 13; ++i)
            for (j = 0; j < 7; ++j)
              for (c = 0; c < 4; ++c) {
                top = tops[i];
                /* the clip: none; a low wall's (y1 two thirds down); a sill's (y0 a third down) with y1 past the view;
                 * a few rows, maybe within one texel's, from y0 below 0 */
                y0 = c == 2 ? (long)vh / 3 : c == 3 ? (long)(h + i) % 7 - 3 : 0;
                y1 = c == 1 ? 2L * (long)vh / 3 : c == 2 ? (long)vh + 9 : c == 3 ? y0 + 1 + (long)(i + j) % 5
                   : (long)vh;
                t0 = j == 0 ? 0 : j == 1 ? 0 : j == 2 ? texh - 1u : j == 3 ? texh / 3u : j == 4 ? 1u : j == 5
                   ? texh / 2u : texh;
                t1 = j == 0 ? texh : j == 1 ? 1u : j == 2 ? texh : j == 3 ? (2u * texh + 2u) / 3u : j == 4
                   ? (texh > 1u ? texh - 1u : 1u) : j == 5 ? texh / 2u + 1u : texh;
                if (t0 > t1)
                    t0 = t1;
                ++checks;
                memset(want, SENT, vh);
                memset(got, SENT, vh);
                memset(ref, SENT, vh);
                memset(want_idx, 0xFF, vh * 2u);
                memset(got_idx, 0xFF, vh * 2u);
                run_rule(want, want_idx, tex, texh, h, vh, top, t0, t1, y0, y1);
                gsr_run_ref(ref, 1, tex, texh, h, vh, (int)top, t0, t1, (int)y0, (int)y1);
                e = run_walk(code, len, rt, h, vh, pitch, tex, texh, top, t0, t1, y0, y1, got, got_idx, &fast,
                             &plain);
                if (e) {
                    printf("  run walk stop %d: top %ld t0 %u t1 %u y0 %ld y1 %ld\n", e, top, t0, t1, y0, y1);
                    fail("the run walk", vh, pitch, texh, h);
                    continue;
                }
                if (memcmp(want, ref, vh))
                    fail("gsr_run_ref against the rule for runs", vh, pitch, texh, h);
                if (memcmp(want, got, vh) || memcmp(want_idx, got_idx, vh * 2u)) {
                    printf("  top %ld t0 %u t1 %u y0 %ld y1 %ld fast %d plain %d\n", top, t0, t1, y0, y1, fast,
                           plain);
                    fail("the run walk against the rule for runs", vh, pitch, texh, h);
                }
                if (fast && plain)
                    ++runs_split;
                else if (fast)
                    ++runs_fast;
                else if (plain)
                    ++runs_plain;
              }
        /* a post as two runs that meet, at the set's top: the whole post, as gsr_col_ref draws it */
        ++checks;
        k = texh / 2u;
        memset(want, SENT, vh);
        memset(ref, SENT, vh);
        gsr_col_ref(want, 1, tex, texh, h, vh, c_rule, c_row0);
        gsr_run_ref(ref, 1, tex, texh, h, vh, (int)ts, 0, k, 0, (int)vh);
        gsr_run_ref(ref, 1, tex, texh, h, vh, (int)ts, k, texh, 0, (int)vh);
        if (memcmp(want, ref, vh))
            fail("two runs that meet against the whole post", vh, pitch, texh, h);
    }
}

int main(void)
{
    static const unsigned vhs[] = { 200, 160, 152, 151, 120, 64, 2, 1 };
    static const unsigned pitches[] = { 320, 336, 16, 4 };
    static const unsigned texhs[] = { 64, 32, 128, 48, 255, 256, 1 };
    unsigned i, j, k, p, vh;

    for (i = 0; i < sizeof vhs / sizeof vhs[0]; ++i)
        for (j = 0; j < sizeof pitches / sizeof pitches[0]; ++j)
            for (k = 0; k < sizeof texhs / sizeof texhs[0]; ++k)
                for (p = 0; p < 6; ++p) {
                    vh = vhs[i];
                    if ((unsigned long)(vh + 2u) * pitches[j] > 65536ul)
                        continue;
                    /* the view's own middle; a horizon below it and one above; a strip below a whole view's top,
                     * one from its middle, and one whose horizon is above it (the short posts wholly outside) */
                    c_rule = p == 0 ? 0u : p == 1 ? vh + 41u : p == 2 ? vh / 2u + 1u : p == 3 ? 3u * vh
                           : p == 4 ? 2u * vh : vh;
                    c_row0 = p == 3 || p == 5 ? vh : p == 4 ? vh / 2u : 0u;
                    one(vh, pitches[j], texhs[k]);
                    if (j % 2u == 0)
                        runs(vh, pitches[j], texhs[k]);
                }
    printf("gsr_check: %u comparisons, %lu pixels by the scalers, runs %lu through them, %lu the plain way and %lu "
           "split, %u failed\n", checks, pixels, runs_fast, runs_plain, runs_split, fails);
    return fails ? 1 : 0;
}
