/* gsr_check.c: the host check of G5a's scaled column (make test-host): gsr_col_ref against the pixel rule stated
 * apart from it, and every scaler gs__gsr_gen makes, run in a model of its five instructions, against gsr_col_ref.
 * Both are src/gsr_ref.c, the same file the library builds.
 *
 * For every view height, pitch and texture height below, and every even height from 2 to 512:
 *   - the scaler's bytes are only the five instructions, and no more than gs__gsr_bound;
 *   - run in the model, it stores only into the view's rows of its own column (a sentinel all round: rows above and
 *     below the view, the columns beside), and its bytes equal gsr_col_ref's, which equal the rule's, with every
 *     texel distinct so a wrong texel shows;
 *   - it reads only texels 0 to texh - 1, and stores once to each row it covers, as many as the rule says.
 * And gsr_col_ref against the rule for every height from 1 to 1,100, odd ones too.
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

static void fail(const char *what, unsigned vh, unsigned pitch, unsigned texh, unsigned h)
{
    if (++fails <= 20)
        printf("FAIL %s: vh %u pitch %u texh %u h %u\n", what, vh, pitch, texh, h);
}

/* The rule, stated apart from gsr_ref.c: the top (vh - h) / 2 toward zero, row r texel (texh r + texh - 1) / h, rows
 * 0 to vh - 1 alone. *rows the rows written. */
static void rule(uint8_t *frame, unsigned pitch, const uint8_t *tex, unsigned texh, unsigned h, unsigned vh,
                 unsigned *rows)
{
    long top = ((long)vh - (long)h) / 2;   /* C99's division is toward zero */
    unsigned long r;
    long y;

    *rows = 0;
    for (r = 0; r < h; ++r) {
        y = top + (long)r;
        if (y < 0 || y >= (long)vh)
            continue;
        frame[(unsigned long)y * pitch] = tex[(texh * r + texh - 1) / h];
        ++*rows;
    }
}

/* The scaler `code` run in the model: A 8 bits, X the column's row 0 in `frame` (the view's row 0 at frame + base),
 * the texture column at `tex`. 0 if it did only what a scaler may. */
static int run(const uint8_t *code, unsigned len, uint8_t *frame, unsigned long frame_len, unsigned base,
               unsigned pitch, unsigned vh, const uint8_t *tex, unsigned texh, unsigned *stores, unsigned *loads)
{
    unsigned pc = 0, y = 0, a = 0, have_a = 0, op;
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

/* Texel t of the column: distinct for every t below 255 (4 and 255 have no common factor), never 0. */
static void texture(uint8_t *tex, unsigned texh, unsigned c)
{
    unsigned t;

    for (t = 0; t < texh; ++t)
        tex[t] = (uint8_t)(1u + (4u * t + 7u * c) % 255u);
}

static void one(unsigned vh, unsigned pitch, unsigned texh)
{
    static uint8_t code[4096], tex[256], want[70000], got[70000], ref[70000];
    const unsigned base = pitch;        /* a row of sentinel above the view, and one below */
    const unsigned long frame_len = (unsigned long)(vh + 2u) * pitch;
    unsigned h, len, bound, rows, stores, loads, y0, y1, r0, e;

    texture(tex, texh, vh + pitch);
    for (h = 2; h <= MAXH; h += 2) {
        ++checks;
        bound = gs__gsr_bound(vh, texh, h);
        if (bound > sizeof code) {
            fail("bound past the buffer", vh, pitch, texh, h);
            continue;
        }
        memset(code, 0xEA, sizeof code);
        len = gs__gsr_gen(code, pitch, vh, texh, h);
        if (len > bound)
            fail("longer than its bound", vh, pitch, texh, h);

        memset(want, SENT, frame_len);
        memset(got, SENT, frame_len);
        memset(ref, SENT, frame_len);
        rule(want + base + COL, pitch, tex, texh, h, vh, &rows);
        gsr_col_ref(ref + base + COL, pitch, tex, texh, h, vh);
        e = (unsigned)run(code, len, got, frame_len, base, pitch, vh, tex, texh, &stores, &loads);
        if (e) {
            printf("  model stop %u\n", e);
            fail("the model", vh, pitch, texh, h);
            continue;
        }
        gs__gsr_rows(vh, h, &y0, &y1, &r0);
        if (rows != y1 - y0 || stores != rows)
            fail("rows stored", vh, pitch, texh, h);
        if (!rows)
            fail("nothing drawn", vh, pitch, texh, h);
        if (loads > rows || loads > texh)
            fail("loads", vh, pitch, texh, h);
        if (memcmp(want, ref, frame_len))
            fail("gsr_col_ref against the rule", vh, pitch, texh, h);
        if (memcmp(want, got, frame_len))
            fail("the scaler against the rule", vh, pitch, texh, h);
        pixels += rows;
    }

    /* gsr_col_ref for any height, odd ones and past 512 too */
    for (h = 1; h <= 1100; ++h) {
        ++checks;
        memset(want, SENT, frame_len);
        memset(ref, SENT, frame_len);
        rule(want + base + COL, pitch, tex, texh, h, vh, &rows);
        gsr_col_ref(ref + base + COL, pitch, tex, texh, h, vh);
        if (memcmp(want, ref, frame_len))
            fail("gsr_col_ref against the rule, any height", vh, pitch, texh, h);
    }
}

int main(void)
{
    static const unsigned vhs[] = { 200, 160, 152, 151, 120, 64, 2, 1 };
    static const unsigned pitches[] = { 320, 336, 16, 4 };
    static const unsigned texhs[] = { 64, 32, 128, 48, 255, 1 };
    unsigned i, j, k;

    for (i = 0; i < sizeof vhs / sizeof vhs[0]; ++i)
        for (j = 0; j < sizeof pitches / sizeof pitches[0]; ++j)
            for (k = 0; k < sizeof texhs / sizeof texhs[0]; ++k)
                if ((unsigned long)(vhs[i] + 2u) * pitches[j] <= 65536ul)
                    one(vhs[i], pitches[j], texhs[k]);
    printf("gsr_check: %u comparisons, %lu pixels by the scalers, %u failed\n", checks, pixels, fails);
    return fails ? 1 : 0;
}
