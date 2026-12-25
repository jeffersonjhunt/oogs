/* gsr_rscene.h: G5b's test scenes of runs, shared by GSR.816 (progs/gsr.c, which draws them by gsr_runs) and
 * test_render.cpp (which draws the same ones on the host by gsr_run_ref and compares the frames). Plain C in
 * fixed-size types only, as gsr_scene.h, whose views, texels and texture sizes these use.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GSR_RSCENE_H
#define GSR_RSCENE_H

#include "gsr_scene.h"

#define RS_FIXED    10u         /* run scenes 0-9 fixed; 10 on seeded */
#define RS_SEEDED   6u
#define RS_COUNT    (RS_FIXED + RS_SEEDED)
#define RS_MAXRUNS  SC_MAXPOSTS

/* The run scenes' views (gsr_scene.h's struct, its split and hog unused). */
static const struct sc_view rs_views[RS_COUNT] = {
    /* the fixed: sprites at the set's centring; objects standing on a road line; a weapon over a view in memory; the
     * big texture's bank line; a placed set (a strip of a taller rule); the surface's second bank; the edges; runs
     * split at the scaler's rows, above and below, in a whole view and in a placed set's; runs clipped to rows */
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 1, 1, 5, 3, 300, 120, 336, 256, 32 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64, 0, 0, 0, 1 },
    { 0, 0, 8, 10, 300, 90, 320, 512, 64, 300, 160 },
    { 0, 0, 0, 205, 320, 35, 320, 512, 64 },
    { 1, 0, 0, 0, 320, 200, 320, 480, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 0, 0, 8, 10, 300, 90, 320, 512, 64, 300, 160 },
    { 1, 0, 0, 0, 320, 200, 320, 512, 64 },
    /* the seeded: both targets, other texture heights, placed sets */
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 1, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 0, 0, 16, 20, 288, 152, 320, 512, 128 },
    { 1, 1, 0, 0, 320, 64, 320, 512, 64, 200, 70 },
    { 0, 0, 40, 0, 240, 151, 320, 300, 48, 300, 0 },
    { 1, 0, 0, 0, 320, 200, 320, 200, 256 },
};

/* A run clipped to no rows but the view's: y0 0 and y1 past the view (taken to its height). */
static void rs_run(struct gsr_run *p, int32_t x, uint16_t w, uint16_t h, uint32_t col, uint16_t texh, uint16_t t0,
                   uint16_t t1, int32_t top)
{
    p->x = (int16_t)x;
    p->w = w;
    p->h = h;
    p->tex = col * texh;
    p->t0 = t0;
    p->t1 = t1;
    p->top = (int16_t)top;
    p->y0 = 0;
    p->y1 = 32767;
}

/* The set's centring for an even h in view v: (rule - h) / 2 - row0, rule 0 the view's height. */
static int32_t rs_centred(const struct sc_view *v, uint16_t h)
{
    return ((int32_t)(v->rule ? v->rule : v->height) - (int32_t)h) / 2 - (int32_t)v->row0;
}

/* A sprite: `sw` columns from x, each 1 to 3 runs of its opaque texels (cuts from `st`), texture columns from col, w
 * screen columns each. Its runs added at p[*n], within RS_MAXRUNS. */
static void rs_sprite(struct gsr_run *p, uint16_t *n, int32_t x, uint16_t sw, uint16_t w, uint16_t h, int32_t top,
                      uint32_t col, uint16_t ncols, uint16_t texh, uint32_t *st)
{
    uint16_t c, k, runs, a, b, cut[6], i, j, t;

    for (c = 0; c < sw && *n + 3u <= RS_MAXRUNS; ++c) {
        runs = (uint16_t)(1u + sc_next(st) % 3u);
        for (i = 0; i < 2u * runs; ++i)
            cut[i] = (uint16_t)(sc_next(st) % (texh + 1ul));
        for (i = 1; i < 2u * runs; ++i)                 /* sorted: the runs in order, apart or meeting */
            for (j = i; j > 0 && cut[j - 1] > cut[j]; --j) {
                t = cut[j];
                cut[j] = cut[j - 1];
                cut[j - 1] = t;
            }
        for (k = 0; k < runs; ++k) {
            a = cut[2u * k];
            b = cut[2u * k + 1u];
            if (a == b && b < texh)
                ++b;
            rs_run(&p[(*n)++], x + (int32_t)c * w, w, h, (col + c) % ncols, texh, a, b, top);
        }
    }
}

/* Run scene k's runs into p (RS_MAXRUNS room): their count. `seed` moves the seeded scenes (7 on). */
static uint16_t rs_runs(uint16_t k, uint32_t seed, struct gsr_run *p)
{
    const struct sc_view *v = &rs_views[k];
    const uint16_t ncols = (uint16_t)(sc_texbytes(v) / v->texh);
    uint32_t st = seed * 2246822519ul + k * 3266489917ul + 7ul, r;
    uint16_t n = 0, i, h, w, sw;
    int32_t x, top;

    if (!st)
        st = 1;
    if (k == 0) {               /* 12 sprites at the set's centring, near and far, overlapping */
        for (i = 0; i < 12u; ++i) {
            h = (uint16_t)(16u + i * 15u);
            rs_sprite(p, &n, (int32_t)(i * 27u) - 10, 24, 1, h, GSR_TOP_SET, i * 31u, ncols, v->texh, &st);
        }
        return n;
    }
    if (k == 1) {               /* objects standing on a road line: each one's foot at its row, its top h above */
        for (i = 0; i < 10u; ++i) {
            h = (uint16_t)(20u + i * 30u);              /* to 290: the tall ones taller than the view */
            top = 110 + (int32_t)i * 9 - (int32_t)h;
            rs_sprite(p, &n, (int32_t)(i * 33u), 20, (uint16_t)(1u + i % 3u), h, top, i * 17u, ncols, v->texh, &st);
        }
        return n;
    }
    if (k == 2) {               /* a weapon at the view's height from its bottom, and one twice as tall */
        rs_sprite(p, &n, 100, 40, 2, 120, 0, 3, ncols, v->texh, &st);
        rs_sprite(p, &n, 20, 30, 1, 240, -120, 50, ncols, v->texh, &st);
        rs_sprite(p, &n, 250, 30, 1, 256, 120 - 256, 90, ncols, v->texh, &st);
        return n;
    }
    if (k == 3) {               /* the big texture's columns either side of its bank line, whole and in parts */
        for (i = 0; i < 160u; ++i) {
            rs_run(&p[n++], (int32_t)i * 2, 2, (uint16_t)(60u + i), ncols - 416u + i * 2u, v->texh, 0, v->texh,
                   GSR_TOP_SET);
            rs_run(&p[n++], (int32_t)i * 2, 1, (uint16_t)(140u + i), ncols - 416u + i * 2u + 1u, v->texh,
                   (uint16_t)(i % 40u), (uint16_t)(24u + i % 40u), 30 - (int32_t)(i % 50u));
        }
        return n;
    }
    if (k == 4 || k == 5) {     /* a placed set, and the second bank: sprites at the set's centring and placed */
        for (i = 0; i < 8u; ++i)
            rs_sprite(p, &n, (int32_t)(i * 40u) - 5, 20, 1, (uint16_t)(30u + i * 50u),
                      i & 1u ? GSR_TOP_SET : (int32_t)(i * 9u) - 40, i * 13u, ncols, v->texh, &st);
        return n;
    }
    if (k == 7) {               /* posts taller than the view, off the set's centring: split, plain above or below */
        for (i = 0; i < 80u; ++i) {
            h = (uint16_t)(202u + (i * 74u) % 300u);
            top = rs_centred(v, h) + (i & 1u ? 1 : -1) * (int32_t)(1u + (i * 13u) % 70u);
            rs_run(&p[n++], (int32_t)i * 4, 4, h, (i * 5u) % ncols, v->texh, (uint16_t)(i % 8u),
                   (uint16_t)(56u + i % 9u), top);
        }
        return n;
    }
    if (k == 8) {               /* a placed set's: posts cut by its strip at the centring, placed off it, both ways */
        for (i = 0; i < 60u; ++i) {
            h = (uint16_t)(40u + (i * 46u) % 400u);
            top = rs_centred(v, h) + (i & 1u ? 1 : -1) * (int32_t)(1u + (i * 7u) % 45u);
            rs_run(&p[n++], (int32_t)i * 5, 5, h, i * 3u, v->texh, 0, v->texh, top);
        }
        return n;
    }
    if (k == 9) {               /* clipped to rows: behind a low wall (y1), over a sill (y0), both, inside one texel */
        for (i = 0; i < 8u; ++i) {                      /* sprites behind a wall whose top is row 120 + i */
            h = (uint16_t)(60u + i * 30u);
            w = n;
            rs_sprite(p, &n, (int32_t)i * 13, 4, 1, h, i & 1u ? GSR_TOP_SET : 130 - (int32_t)h, i * 7u, ncols,
                      v->texh, &st);
            for (; w < n; ++w)
                p[w].y1 = (int16_t)(120u + i);
        }
        for (i = 0; i < 8u; ++i) {                      /* seen over a sill whose last row is 59 + i */
            h = (uint16_t)(80u + i * 36u);
            w = n;
            rs_sprite(p, &n, 110 + (int32_t)i * 13, 4, 1, h, i & 1u ? GSR_TOP_SET : 40 - (int32_t)i * 9, i * 11u,
                      ncols, v->texh, &st);
            for (; w < n; ++w)
                p[w].y0 = (int16_t)(60u + i);
        }
        for (i = 0; i < 8u; ++i) {                      /* through a window, rows 70 + i to 150 - i, tall ones split */
            h = (uint16_t)(150u + i * 45u);
            w = n;
            top = i & 1u ? GSR_TOP_SET : rs_centred(v, h) + 30 - (int32_t)i * 6;
            rs_sprite(p, &n, 220 + (int32_t)i * 8, 4, 1, h, top, i * 5u, ncols, v->texh, &st);
            for (; w < n; ++w) {
                p[w].y0 = (int16_t)(70u + i);
                p[w].y1 = (int16_t)(150u - i);
            }
        }
        for (i = 0; i < 48u && n + 6u <= RS_MAXRUNS; ++i) {   /* a few rows inside one texel's (h 400: 6 or 7 each) */
            top = i & 1u ? GSR_TOP_SET : -60 - (int32_t)i;
            rs_run(&p[n], 240 + (int32_t)i, 1, 400, 60u + i, v->texh, 0, v->texh, top);
            h = (uint16_t)((top == GSR_TOP_SET ? rs_centred(v, 400) : top) + (int32_t)((20u + i) * 400u / 64u));
            p[n].y0 = (int16_t)(h + 1u + i % 3u);       /* texel 20 + i's first row, + 1 to 3 */
            p[n].y1 = (int16_t)(p[n].y0 + 1 + (int16_t)(i / 3u % 3u));
            ++n;
        }
        if (n + 5u > RS_MAXRUNS)                        /* (room for the five after: 341 at most, of 400) */
            return n;
        rs_run(&p[n], 300, 2, 120, 3, v->texh, 0, 64, 20);  /* y1 at y0, below it, both past the view, y0 under 0 */
        p[n].y0 = 50;
        p[n++].y1 = 50;
        rs_run(&p[n], 302, 2, 120, 4, v->texh, 0, 64, 20);
        p[n].y0 = 90;
        p[n++].y1 = 40;
        rs_run(&p[n], 304, 2, 120, 5, v->texh, 0, 64, 20);
        p[n].y0 = 300;
        p[n++].y1 = 400;
        rs_run(&p[n], 306, 2, 120, 6, v->texh, 0, 64, 20);
        p[n].y0 = -32767 - 1;
        p[n++].y1 = 60;
        rs_run(&p[n], 308, 2, 120, 7, v->texh, 0, 64, 20);
        p[n].y0 = -5;
        p[n++].y1 = -1;
        return n;
    }
    if (k == 6) {               /* the edges: off both sides, above and below the view, t0 = t1, h 0, 1 and past hmax */
        rs_run(&p[n++], -32768L, 32770u, 90, 7, v->texh, 0, 64, GSR_TOP_SET);
        rs_run(&p[n++], 316, 100, 300, 9, v->texh, 10, 50, -20);
        rs_run(&p[n++], 320, 5, 100, 11, v->texh, 0, 64, 0);
        rs_run(&p[n++], -40, 40, 100, 13, v->texh, 0, 64, 0);
        rs_run(&p[n++], 150, 0, 100, 14, v->texh, 0, 64, 0);
        rs_run(&p[n++], 10, 3, 100, 15, v->texh, 0, 64, -100);         /* just above: nothing */
        rs_run(&p[n++], 14, 3, 100, 16, v->texh, 0, 64, -99);          /* its last row alone */
        rs_run(&p[n++], 18, 3, 100, 17, v->texh, 0, 64, 200);          /* just below: nothing */
        rs_run(&p[n++], 22, 3, 100, 18, v->texh, 0, 64, 199);          /* its first row alone */
        rs_run(&p[n++], 26, 3, 100, 19, v->texh, 20, 20, 0);           /* t0 = t1: nothing */
        rs_run(&p[n++], 30, 3, 0, 20, v->texh, 0, 64, 50);
        rs_run(&p[n++], 34, 3, 1, 21, v->texh, 0, 64, 50);
        rs_run(&p[n++], 38, 3, 600, 22, v->texh, 0, 64, -150);         /* drawn as hmax (480) */
        rs_run(&p[n++], 42, 3, 65535u, 23, v->texh, 30, 34, GSR_TOP_SET);
        rs_run(&p[n++], 46, 3, 480, 24, v->texh, 63, 64, -32767);
        rs_run(&p[n++], 50, 3, 480, 25, v->texh, 0, 1, 32767);
        for (i = 0; i < 64u; ++i)                                       /* one texel each, a post's every texel */
            rs_run(&p[n++], 60 + (int32_t)(i % 4u), 1, 150, 30, v->texh, i, (uint16_t)(i + 1u), 25 + (int32_t)i / 4);
        for (i = 0; i < 40u; ++i)                                       /* tall, at many tops: the plain way */
            rs_run(&p[n++], 100 + (int32_t)i * 5, 4, (uint16_t)(250u + i * 6u), 40u + i, v->texh, (uint16_t)i,
                   (uint16_t)(64u - i / 2u), (int32_t)i * 13 - 300);
        return n;
    }
    n = (uint16_t)(30u + sc_next(&st) % 200ul);         /* seeded: runs anywhere, sprites among them */
    for (i = 0; i < n;) {
        r = sc_next(&st);
        if ((r & 7u) == 0 && i + 3u * 16u < RS_MAXRUNS) {
            sw = (uint16_t)(4u + (r >> 3) % 12u);
            h = (uint16_t)(2u + (r >> 8) % (v->hmax + 20ul));
            /* each draw from st its own statement: the order of a call's arguments is the compiler's */
            top = (r >> 20) & 1u ? GSR_TOP_SET
                : (int32_t)(sc_next(&st) % (v->height + 2ul * h + 1ul)) - (int32_t)h;
            x = (int32_t)(sc_next(&st) % (v->width + 20ul)) - 10;
            r = sc_next(&st) % ncols;
            rs_sprite(p, &i, x, sw, 1, h, top, r, ncols, v->texh, &st);
            if (i > n)
                n = i;
            continue;
        }
        x = (int32_t)(sc_next(&st) % (v->width + 40ul)) - 20;
        w = (r & 15u) == 1u ? 0u : (uint16_t)(1u + (r >> 4) % 4u);
        h = (uint16_t)(sc_next(&st) % (v->hmax + 40ul));
        r = sc_next(&st);
        {
            uint16_t a = (uint16_t)(r % (v->texh + 1ul)), b = (uint16_t)((r >> 12) % (v->texh + 1ul));
            if (a > b) {
                uint16_t t = a;
                a = b;
                b = t;
            }
            top = (r >> 24) % 3u == 0 ? GSR_TOP_SET
                : (int32_t)(sc_next(&st) % (v->height + 2ul * h + 1ul)) - (int32_t)h;
            rs_run(&p[i], x, w, h, sc_next(&st) % ncols, v->texh, a, b, top);
            if ((r >> 26) % 4u == 0) {                  /* clipped to rows, some of the view's or none */
                p[i].y0 = (int16_t)(sc_next(&st) % (v->height + 20ul)) - 10;
                p[i].y1 = (int16_t)(sc_next(&st) % (v->height + 20ul)) - 10;
            }
            ++i;
        }
    }
    return n;
}

/* Run scene 0's walls, drawn after its runs at one of their heights: 320 posts of h 106. */
#define RS_WALLH 106u
static uint16_t rs_walls(struct gsr_col *p, uint16_t texh, uint16_t ncols)
{
    uint16_t i;

    for (i = 0; i < 320u; ++i) {
        p[i].x = (int16_t)i;
        p[i].w = 1;
        p[i].h = RS_WALLH;
        p[i].tex = (uint32_t)((i * 3u) % ncols) * texh;
    }
    return 320;
}

#endif
