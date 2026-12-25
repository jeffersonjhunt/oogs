/* gsr_scene.h: G5a's test scenes, shared by GSR.816 (progs/gsr.c, which draws them by gsr_cols) and test_render.cpp
 * (which draws the same ones on the host by gsr_col_ref and compares the frames). Plain C in fixed-size types only,
 * so cl65 (int 16 bits) and the host (int 32) make the same posts.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GSR_SCENE_H
#define GSR_SCENE_H

#include <stdint.h>

#define SC_TEXBYTES 16384u      /* the texture: 16 KB of columns, texh bytes each */
#define SC_BIGBYTES 81920ul     /* the big texture: 80 KB from a bank's start, so across a bank line */
#define SC_MAXPOSTS 400u
#define SC_FIXED    11u         /* scenes 0-10 fixed; 11 on seeded */
#define SC_SEEDED   8u
#define SC_COUNT    (SC_FIXED + SC_SEEDED)
#define SC_RAMSKIP  256u        /* a frame in memory starts this far into its bank, in the scenes that say so */

/* Texel t of texture column c: distinct within a column for texh up to 255 (4 and 255 share no factor), never 0, so
 * the frames' background 0 is a sentinel no texel is. */
static uint8_t sc_texel(uint16_t t, uint16_t c)
{
    return (uint8_t)(1u + (uint16_t)((4ul * t + 7ul * c) % 255ul));
}

/* A scene's view and target. */
struct sc_view {
    uint8_t ram;                /* 1: a frame in memory; 0: the 320 x 200 surface (320 x 240 bytes: its second bank
                                 * from row 205) */
    uint8_t skip;               /* (ram) the frame at SC_RAMSKIP into its bank */
    uint16_t x0, y0, width, height, pitch, hmax, texh;
    uint16_t rule, row0;        /* the placement (gsr_view's) */
    uint16_t split;             /* not 0: drawn as two strips, rows 0 to split - 1 and the rest, each its own set
                                 * placed in the whole view, which the host draws whole */
    uint8_t big;                /* the texture SC_BIGBYTES, its columns from both sides of its bank line */
    uint8_t hog;                /* drawn first with OODOS's memory all taken (GS_E_NOMEM), then again with it back */
};

static uint32_t sc_texbytes(const struct sc_view *v)
{
    return v->big ? SC_BIGBYTES : SC_TEXBYTES;
}

static const struct sc_view sc_views[SC_COUNT] = {
    /* the fixed: far (24), mid (128), close (400), the edge heights, the widths and edges, all on the surface */
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 480, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    /* the fixed, placed and banked: a view in the surface's second bank; a horizon below the view's middle, and one
     * above the view's top (a strip of a taller rule: the short posts wholly above it); one view drawn as two strips;
     * the big texture; memory run out */
    { 0, 0, 0, 205, 320, 35, 320, 512, 64 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64, 280, 0 },
    { 0, 0, 8, 10, 300, 90, 320, 512, 64, 300, 160 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64, 0, 0, 83 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64, 0, 0, 0, 1 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 64, 0, 0, 0, 0, 1 },
    /* the seeded: both targets, views inside them, other texture heights and hmax, two placed */
    { 0, 0, 0, 0, 320, 200, 320, 512, 64 },
    { 1, 0, 0, 0, 320, 200, 320, 480, 64 },
    { 0, 0, 16, 20, 288, 152, 320, 512, 64 },
    { 1, 1, 5, 3, 300, 120, 336, 256, 32 },
    { 0, 0, 0, 0, 320, 200, 320, 512, 128 },
    { 1, 0, 0, 0, 320, 200, 320, 200, 64 },
    { 0, 0, 40, 0, 240, 151, 320, 300, 48, 300, 0 },
    { 1, 1, 0, 0, 320, 64, 320, 512, 64, 200, 70 },
};

static uint32_t sc_next(uint32_t *s)          /* xorshift32 */
{
    uint32_t x = *s;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static void sc_post(struct gsr_col *p, int32_t x, uint16_t w, uint16_t h, uint32_t col, uint16_t texh)
{
    p->x = (int16_t)x;
    p->w = w;
    p->h = h;
    p->tex = col * texh;
}

/* The edge heights, each a post 8 wide: the ones made even, 0, the ends of the texture's own sizes, the view's,
 * hmax's (480 here) and past it. */
static const uint16_t sc_edges[] = {
    0, 1, 2, 3, 4, 5, 62, 63, 64, 65, 66, 126, 127, 128, 129, 130, 198, 199, 200, 201, 202, 203, 204,
    398, 400, 476, 478, 479, 480, 481, 482, 1000, 65535u
};

/* Scene k's posts into p (SC_MAXPOSTS room): their count. `seed` moves the seeded scenes (5 on). */
static uint16_t sc_posts(uint16_t k, uint32_t seed, struct gsr_col *p)
{
    const struct sc_view *v = &sc_views[k];
    const uint16_t ncols = (uint16_t)(sc_texbytes(v) / v->texh);
    uint32_t st, r;
    uint16_t n = 0, i, w, h;
    int32_t x;

    if (k <= 2) {
        h = k == 0 ? 24u : k == 1 ? 128u : 400u;
        for (i = 0; i < 320; ++i)
            sc_post(&p[n++], i, 1, h, (uint32_t)(i * 3u) % ncols, v->texh);
        return n;
    }
    if (k == 3) {
        for (i = 0; i < sizeof sc_edges / sizeof sc_edges[0]; ++i)
            sc_post(&p[n++], (int32_t)i * 9 + 1, 8, sc_edges[i], i, v->texh);
        return n;
    }
    if (k == 4) {
        /* posts 1 to 8 wide side by side from x -3; then the edges: one from far left over columns 0 and 1, one
         * hanging off the right, ones wholly past it or left of it, one 0 wide */
        for (x = -3, w = 1; x < 280; x += w, w = (uint16_t)(w % 8u + 1u), ++n)
            sc_post(&p[n], x, w, (uint16_t)(20ul + (uint32_t)(x + 3) * 7ul % 300ul), n, v->texh);
        sc_post(&p[n++], -32768L, 32770u, 90, 7, v->texh);
        sc_post(&p[n++], 316, 100, 300, 9, v->texh);
        sc_post(&p[n++], 320, 5, 100, 11, v->texh);
        sc_post(&p[n++], 32767L, 65535u, 100, 12, v->texh);
        sc_post(&p[n++], -40, 40, 100, 13, v->texh);
        sc_post(&p[n++], 150, 0, 100, 14, v->texh);
        sc_post(&p[n++], 300, 3, 2, 15, v->texh);
        return n;
    }
    if (k < SC_FIXED) {
        /* walls of many heights, near and far; with the big texture, its columns 416 from its end on (texh 64:
         * offsets 55,296 to 75,775, its bank line at 65,536 among them) */
        for (i = 0; i < 320; ++i)
            sc_post(&p[n++], i, 1, (uint16_t)(20u + (uint16_t)((uint32_t)i * 7ul % 300ul)),
                    v->big ? (uint32_t)(ncols - 416u + i) : (uint32_t)(i * 3u) % ncols, v->texh);
        return n;
    }
    st = seed * 2654435761ul + k * 40503ul + 1ul;
    if (!st)
        st = 1;
    n = (uint16_t)(40u + sc_next(&st) % 300ul);
    for (i = 0; i < n; ++i) {
        x = (int32_t)(sc_next(&st) % (v->width + 40ul)) - 20;
        r = sc_next(&st);
        w = (r & 15u) == 0 ? 0u : (uint16_t)(1u + (r >> 4) % 8u);
        r = sc_next(&st);
        switch (r & 3u) {
        case 0:
            h = (uint16_t)((r >> 2) % (v->height + 1ul));       /* in the view */
            break;
        case 1:
            h = (uint16_t)((r >> 2) % (v->hmax + 40ul));        /* to past hmax */
            break;
        case 2:
            h = (uint16_t)(2u + 2u * (uint16_t)((r >> 2) % (v->hmax / 2u)));   /* one of the scalers */
            break;
        default:
            h = (uint16_t)(r >> 8);                             /* any at all */
            break;
        }
        sc_post(&p[i], x, w, h, sc_next(&st) % ncols, v->texh);
    }
    return n;
}

#endif
