/* gsr.c: OOGS's scaled columns (gs/gsr.h): the sets of scalers, the textures, gsr_cols's checks and target, and the
 * making of a scaler the first time its height is drawn. The pixel rule and the generator are gsr_ref.c's; the list
 * is walked in assembly (gsr_col.s), which calls back here (gs__gsr_make) for a height not made yet.
 *
 * A set's memory is OODOS's (MEM_ALLOC, never across a bank): its table of scalers, an entry of 4 bytes for each
 * even height to hmax (the scaler's address less one, for the RTL into it, and its bank; bank 0: not made), and its
 * blocks of code, the first 4 KB and each after twice the last, to 32 KB, linked by their first 4 bytes. A scaler is
 * placed whole in one block, so each lies within one bank, as the 65816's code must.
 *
 * gsr_runs adds, the first time it is called on a set, a second table (an entry of 4 bytes for each even height: its
 * run table's address, bank 0 not made) with the view's row offsets after it (y * pitch, y 0 to the view's height),
 * and, the first time a run of a height is drawn, that height's run table (gsr_gen.h's), in the blocks with the code.
 *
 * Jobs (oogs issue 23): gsr_cols_at draws as gsr_cols does but into the address it is given, with no surface table
 * and no field of the set touched but the scalers', so a part on any thread may call it. A height is made under one
 * lock, gs__mklk (a C11 mutex: no OODOS call unless another thread holds it), and the entry looked at again under it,
 * so two parts that miss together make it once; its bank is written last, and the walk reads the bank first.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <threads.h>
#include "gs_int.h"
#include "gsr_gen.h"

#define NSETS        8u
#define NTEX         32u
#define FIRST_PAGES  16u        /* a set's first block of code, 4 KB */
#define MAX_PAGES    128u       /* the largest, 32 KB */
#define VIEW_MAX     4096u
#define HMAX_MAX     512u
#define TEXH_MAX     256u
#define RULE_MAX     8192u
#define VIEW_G5A     24u        /* struct gsr_view's bytes to texh: a record may end there (rule and row0 0) */

struct gsr_set {
    uint8_t open;
    uint8_t onsurf;             /* the target is `surf` (else the frame at `mem`) */
    gss_surface *surf;
    uint16_t gen;               /* surf's record's generation at gsr_open */
    uint32_t offset;            /* with surf: the view's top left from the surface's first byte (in any of its banks) */
    uint32_t mem;               /* with a frame in memory: the view's top left */
    uint16_t pitch, width, height, hmax, texh, rule, row0;
    uint32_t tbl;               /* the table: hmax / 2 entries */
    uint32_t block;             /* the block being filled; 0 none yet */
    uint16_t used, room;        /* its bytes used, and its bytes */
    uint16_t next_pages;        /* the next block's */
    uint32_t first;             /* the newest block: the list's head, each block's first 4 bytes the one before */
    uint16_t heights, blocks;
    uint32_t code, memory;
    uint16_t posts;             /* drawn by the last gsr_cols or gsr_runs */
    uint32_t rtbl;              /* gsr_runs's table of run tables, the view's row offsets after it; 0 none yet */
    uint16_t tables;
    uint32_t table_bytes;
};

struct gsr_tex {
    uint8_t open;
    uint32_t ram;
    uint32_t bytes;
};

/* What gsr_cols gives the walk (gsr_col.s's J_ offsets). */
struct gs__gsr_job {
    uint32_t list;              /*  0: the posts */
    uint16_t n;                 /*  4 */
    uint16_t width;             /*  6: the view's */
    uint16_t base;              /*  8: the view's top left in its bank */
    uint16_t bank;              /* 10: that bank */
    uint32_t tbl;               /* 12: the table, less 4 (an entry's offset is 2h) */
    uint16_t hmax;              /* 16 */
    uint32_t tex;               /* 18: the texture's first byte */
    uint32_t texlim;            /* 22: the largest offset a texture column may start at */
    gsr_set *set;               /* 26: for gs__gsr_make */
    uint16_t done;              /* 30: out: the posts walked: n, or those before the one refused */
    uint16_t banklim;           /* 32: the largest address in a bank a column may start at: $10000 - texh */
    /* gsr_runs's, after: */
    uint32_t rtbl;              /* 34: the table of run tables, less 4 (an entry's offset is 2h) */
    uint32_t vrow;              /* 38: the view's row offsets: y * pitch, a word each, y 0 to vh */
    uint16_t vh;                /* 42: the view's height */
    uint16_t texh;              /* 44 */
    uint16_t pitch;             /* 46 */
    uint16_t pdbr;              /* 48: (the walk's) the program's data bank */
};
unsigned gs__gsr_walk(struct gs__gsr_job *j);
unsigned gs__gsr_rwalk(struct gs__gsr_job *j);
unsigned gs__gsr_make(gsr_set *s, unsigned h);
unsigned gs__gsr_rmake(gsr_set *s, unsigned h);

/* The makers' lock: every scaler and run table is made under it (a plain mutex, all 0 to start). */
mtx_t gs__mklk;

static gsr_set sets[NSETS];
static gsr_tex texs[NTEX];

/* ---- OODOS's memory -------------------------------------------------------------------------------------------- */

/* `pages` within one bank: the address, or 0 with *e the error. */
static uint32_t alloc(unsigned pages, unsigned *e)
{
    struct gs__mem_alloc b;

    b.len = sizeof b;
    b.flags = 0;
    b.pages = (uint16_t)pages;
    b.bank = 0;
    *e = oodos_callp(GS__MEM_ALLOC, &b);
    return *e ? 0 : (uint32_t)oodos_x << 16 | oodos_a;
}

static void release(gsr_set *s)
{
    uint32_t b = s->first, next;

    while (b) {
        next = *(const uint32_t *)b;
        oodos_call(GS__MEM_FREE, b);
        b = next;
    }
    if (s->tbl)
        oodos_call(GS__MEM_FREE, s->tbl);
    if (s->rtbl)
        oodos_call(GS__MEM_FREE, s->rtbl);
    s->open = 0;
    s->tbl = s->first = s->block = s->rtbl = 0;
}

static void close_all(void)
{
    unsigned i;

    for (i = 0; i < NSETS; ++i)
        if (sets[i].open)
            release(&sets[i]);
    for (i = 0; i < NTEX; ++i)
        texs[i].open = 0;
}

static int set_ok(const gsr_set *s)
{
    unsigned i;

    for (i = 0; i < NSETS; ++i)
        if (s == &sets[i])
            return s->open;
    return 0;
}

static int tex_ok(const gsr_tex *t)
{
    unsigned i;

    for (i = 0; i < NTEX; ++i)
        if (t == &texs[i])
            return t->open;
    return 0;
}

/* ---- sets ------------------------------------------------------------------------------------------------------ */

unsigned gsr_open(const struct gsr_view *v, gsr_set **out)
{
    gsr_set *s;
    gss_surface *f;
    uint32_t first, last;
    unsigned i, pitch, pages, e, rule, row0;
    uint8_t *t;

    if (!gs__inited)
        return GS_E_INIT;
    if (!v || !out || v->len < VIEW_G5A || !v->surf == !v->mem)
        return GS_E_BADARG;
    rule = v->len >= 26u ? v->rule : 0u;
    row0 = v->len >= 28u ? v->row0 : 0u;
    if (!v->width || v->width > VIEW_MAX || !v->height || v->height > VIEW_MAX || (v->hmax & 1) || !v->hmax ||
        v->hmax > HMAX_MAX || !v->texh || v->texh > TEXH_MAX || rule > RULE_MAX || row0 >= RULE_MAX)
        return GS_E_BADARG;
    f = v->surf;
    if (f) {
        if (!f->handle || gs__surf_find(f->handle) != f || f->format != GS_I8 || !(f->flags & GSS_BANK))
            return GS_E_BADARG;
        pitch = f->pitch;
        if ((v->pitch && v->pitch != pitch) || (uint32_t)v->x0 + v->width > f->width ||
            (uint32_t)v->y0 + v->height > f->height)
            return GS_E_BADARG;
        first = (uint32_t)v->y0 * pitch + v->x0;
    } else {
        pitch = v->pitch;
        if ((uint32_t)v->x0 + v->width > pitch)
            return GS_E_BADARG;
        first = (uint32_t)v->mem + (uint32_t)v->y0 * pitch + v->x0;
    }
    last = first + (uint32_t)(v->height - 1u) * pitch + v->width - 1u;
    if ((first >> 16) != (last >> 16))
        return GS_E_BADARG;     /* the view crosses a bank (a surface's start is at one: GSS_BANK) */

    for (i = 0; i < NSETS && sets[i].open; ++i)
        ;
    if (i == NSETS)
        return GS_E_FULL;
    s = &sets[i];
    pages = (v->hmax * 2u + 255u) >> 8;     /* hmax / 2 entries of 4 bytes */
    s->tbl = alloc(pages, &e);
    if (!s->tbl)
        return e;
    t = (uint8_t *)s->tbl;
    for (i = 0; i < v->hmax * 2u; ++i)
        t[i] = 0;
    s->open = 1;
    s->onsurf = f != 0;
    s->surf = f;
    s->gen = f ? gs__surf_gen(f) : GS__NO_GEN;
    s->offset = f ? first : 0;
    s->mem = f ? 0 : first;
    s->pitch = (uint16_t)pitch;
    s->width = v->width;
    s->height = v->height;
    s->hmax = v->hmax;
    s->texh = v->texh;
    s->rule = (uint16_t)rule;
    s->row0 = (uint16_t)row0;
    s->posts = 0;
    s->block = s->first = 0;
    s->used = s->room = 0;
    s->next_pages = FIRST_PAGES;
    s->heights = 0;
    s->tables = 0;
    s->table_bytes = 0;
    s->rtbl = 0;
    s->blocks = 1;
    s->code = 0;
    s->memory = (uint32_t)pages << 8;
    gs__hooks.rnd_shutdown = close_all;
    *out = s;
    return GS_OK;
}

unsigned gsr_close(gsr_set *s)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!set_ok(s))
        return GS_E_BADARG;
    release(s);
    return GS_OK;
}

unsigned gsr_info(const gsr_set *s, struct gsr_info *i)
{
    struct gsr_info k;
    const uint8_t *from = (const uint8_t *)&k;
    uint8_t *to;
    unsigned n, b;

    if (!gs__inited)
        return GS_E_INIT;
    if (!set_ok(s) || !i || i->len < 2)
        return GS_E_BADARG;
    k.heights = s->heights;
    k.code = s->code;
    k.memory = s->memory;
    k.blocks = s->blocks;
    k.posts = s->posts;
    k.tables = s->tables;
    k.table_bytes = s->table_bytes;
    n = i->len < sizeof k ? i->len : sizeof k;
    to = (uint8_t *)i;
    for (b = 2; b < n; ++b)
        to[b] = from[b];
    i->len = (uint16_t)n;
    return GS_OK;
}

/* The scaler for h (even, 2 to hmax), called by the walk the first time h is drawn: made in the set's block, a new
 * block taken when it hasn't the room, and the table's entry filled. 0, or MEM_ALLOC's error. */
/* `need` bytes in the set's block, a new block taken when it hasn't the room: their address, or 0 with *e
 * MEM_ALLOC's error. */
static uint32_t room(gsr_set *s, unsigned need, unsigned *e)
{
    unsigned pages, least;
    uint32_t b;

    if (!s->block || (unsigned)(s->room - s->used) < need) {
        least = (need + 4u + 255u) >> 8;
        pages = s->next_pages < least ? least : s->next_pages;
        while ((b = alloc(pages, e)) == 0 && pages > least)
            pages = pages / 2u < least ? least : pages / 2u;    /* short of memory: a smaller block */
        if (!b)
            return 0;
        *(uint32_t *)b = s->first;
        s->first = s->block = b;
        s->used = 4;
        s->room = (uint16_t)(pages << 8);
        s->next_pages = (uint16_t)(pages * 2u > MAX_PAGES ? MAX_PAGES : pages * 2u);
        ++s->blocks;
        s->memory += (uint32_t)pages << 8;
    }
    *e = 0;
    return s->block + s->used;
}

unsigned gs__gsr_make(gsr_set *s, unsigned h)
{
    unsigned need, len, e;
    struct gs__gsr_gen g;
    uint32_t at;
    /* volatile (R30-3): the bank is stored last, in this order, whatever the compiler does */
    volatile uint8_t *entry = (volatile uint8_t *)s->tbl + (h / 2u - 1u) * 4u;
    uint16_t lo;

    mtx_lock(&gs__mklk);
    if (entry[2]) {             /* made meanwhile, by a part on another thread */
        mtx_unlock(&gs__mklk);
        return GS_OK;
    }
    need = gs__gsr_bound(s->height, s->rule, s->row0, s->texh, h);
    at = room(s, need, &e);
    if (!at) {
        mtx_unlock(&gs__mklk);
        return e;
    }
    gs__gsr_start(&g, s->pitch, s->height, s->rule, s->row0, s->texh, h);
    len = gs__gsr_emit((uint8_t *)at, &g);
    s->used += (uint16_t)len;
    s->code += len;
    ++s->heights;
    lo = (uint16_t)((uint16_t)at - 1u);     /* the RTL into it adds 1 (a block's code never starts at $0000) */
    entry[0] = (uint8_t)lo;
    entry[1] = (uint8_t)(lo >> 8);
    entry[3] = 0;
    entry[2] = (uint8_t)(at >> 16);         /* last: whole once its bank isn't 0 (the walk reads the bank first) */
    mtx_unlock(&gs__mklk);
    return GS_OK;
}

/* The run table for h (even, 2 to hmax), called by the run walk the first time a run of height h is drawn: made in
 * the set's block, as a scaler is, and gsr_runs's table's entry filled. 0, or MEM_ALLOC's error. */
unsigned gs__gsr_rmake(gsr_set *s, unsigned h)
{
    unsigned need = gs__gsr_rbound(s->height, s->rule, s->row0, s->texh, h), len, e;
    uint32_t at;
    volatile uint8_t *entry;    /* (volatile: the bank stored last, as gs__gsr_make's) */

    mtx_lock(&gs__mklk);        /* room() shares the set's blocks with the scalers a part may be making */
    at = room(s, need, &e);
    if (!at) {
        mtx_unlock(&gs__mklk);
        return e;
    }
    len = gs__gsr_rtab((uint8_t *)at, s->pitch, s->height, s->rule, s->row0, s->texh, h);
    s->used += (uint16_t)len;
    s->table_bytes += len;
    ++s->tables;
    entry = (volatile uint8_t *)s->rtbl + (h / 2u - 1u) * 4u;
    entry[0] = (uint8_t)at;
    entry[1] = (uint8_t)(at >> 8);
    entry[3] = 0;
    entry[2] = (uint8_t)(at >> 16);
    mtx_unlock(&gs__mklk);
    return GS_OK;
}

/* gsr_runs's table of run tables (none made: every entry 0) and the view's row offsets, in one block of their own. */
static unsigned run_tables(gsr_set *s)
{
    unsigned bytes = s->hmax * 2u + (s->height + 1u) * 2u, pages = (bytes + 255u) >> 8, i, e;
    uint32_t m;
    uint8_t *p;
    uint16_t *row;
    uint16_t off;

    m = alloc(pages, &e);
    if (!m)
        return e;
    p = (uint8_t *)m;
    for (i = 0; i < s->hmax * 2u; ++i)
        p[i] = 0;
    row = (uint16_t *)(m + s->hmax * 2u);
    for (i = 0, off = 0; i <= s->height; ++i, off = (uint16_t)(off + s->pitch))
        row[i] = off;
    s->rtbl = m;
    ++s->blocks;
    s->memory += (uint32_t)pages << 8;
    s->table_bytes += bytes;
    return GS_OK;
}

/* ---- textures -------------------------------------------------------------------------------------------------- */

unsigned gsr_tex_open(const void *ram, uint32_t bytes, gsr_tex **out)
{
    uint32_t a = (uint32_t)ram;
    unsigned i;

    if (!gs__inited)
        return GS_E_INIT;
    if (!ram || !out || !bytes || a > 0xFFFFFFul || bytes > 0x1000000ul - a)
        return GS_E_BADARG;     /* past the 24-bit addresses */
    for (i = 0; i < NTEX && texs[i].open; ++i)
        ;
    if (i == NTEX)
        return GS_E_FULL;
    texs[i].open = 1;
    texs[i].ram = a;
    texs[i].bytes = bytes;
    gs__hooks.rnd_shutdown = close_all;
    *out = &texs[i];
    return GS_OK;
}

unsigned gsr_tex_close(gsr_tex *t)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!tex_ok(t))
        return GS_E_BADARG;
    t->open = 0;
    return GS_OK;
}

/* ---- drawing --------------------------------------------------------------------------------------------------- */

unsigned gsr_path(unsigned path)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (path > GSR_CARD)
        return GS_E_BADARG;
    if (path == GSR_CARD && !(gs__caps.flags2 & GSC2_SCOL))
        return GS_E_UNSUPP;
    gs__rpath = (uint8_t)path;
    return GS_OK;
}

/* The walk's job: `list` of n posts or runs of t into s's view, its top left at a. */
static void job_of(struct gs__gsr_job *j, gsr_set *s, const gsr_tex *t, const void *list, unsigned n, uint32_t a)
{
    j->list = (uint32_t)list;
    j->n = (uint16_t)n;
    j->width = s->width;
    j->base = (uint16_t)a;
    j->bank = (uint16_t)(a >> 16);
    j->tbl = s->tbl - 4u;
    j->hmax = s->hmax;
    j->tex = t->ram;
    j->texlim = t->bytes - s->texh;
    j->banklim = (uint16_t)(0x10000ul - s->texh);
    j->set = s;
    j->rtbl = s->rtbl - 4u;
    j->vrow = s->rtbl + (uint32_t)s->hmax * 2u;
    j->vh = s->height;
    j->texh = s->texh;
    j->pitch = s->pitch;
    j->pdbr = 0;
}

/* gsr_cols's and gsr_runs's checks, the target locked and the job filled, then the walk; the posts walked kept. */
static unsigned walk(gsr_set *s, const gsr_tex *t, const void *list, unsigned n, int runs)
{
    struct gs__gsr_job j;
    uint32_t a;
    void *addr;
    unsigned e, u;

    if (!gs__inited)
        return GS_E_INIT;
    if (!set_ok(s) || !tex_ok(t) || (n && !list))
        return GS_E_BADARG;
    s->posts = 0;
    if (gs__rpath == GSR_CARD)
        return GS_E_UNSUPP;     /* (GSC2_SCOL is never set yet: gsr_path refuses GSR_CARD) */
    if (!n)
        return GS_OK;
    if (t->bytes < s->texh)
        return GS_E_BADARG;     /* not one whole column */
    if (runs && !s->rtbl) {
        e = run_tables(s);
        if (e)
            return e;
    }
    if (s->onsurf) {
        if (gs__surf_gen(s->surf) != s->gen)
            return GS_E_STATE;  /* freed since gsr_open */
        e = gss_lock(s->surf, &addr);
        if (e)
            return e;
        a = (uint32_t)addr + s->offset;
    } else {
        a = s->mem;
    }
    job_of(&j, s, t, list, n, a);
    e = runs ? gs__gsr_rwalk(&j) : gs__gsr_walk(&j);
    s->posts = j.done;
    if (s->onsurf) {
        u = gss_unlock(s->surf);
        if (!e)
            e = u;
    }
    return e;
}

unsigned gsr_cols(gsr_set *s, const gsr_tex *t, const struct gsr_col *c, unsigned n)
{
    return walk(s, t, c, n, 0);
}

unsigned gsr_runs(gsr_set *s, const gsr_tex *t, const struct gsr_run *r, unsigned n)
{
    return walk(s, t, r, n, 1);
}

/* As gsr_cols, into the view whose top left is at addr, from any thread: no surface locked, no field of the set
 * written but its scalers' (each made under gs__mklk), the posts drawn in *posts. */
unsigned gsr_cols_at(gsr_set *s, const gsr_tex *t, const struct gsr_col *c, unsigned n, unsigned long addr,
                     unsigned *posts)
{
    struct gs__gsr_job j;
    unsigned e;

    if (posts)
        *posts = 0;
    if (!gs__inited)
        return GS_E_INIT;
    if (!set_ok(s) || !tex_ok(t) || (n && !c))
        return GS_E_BADARG;
    if (gs__rpath == GSR_CARD)
        return GS_E_UNSUPP;
    if (!n)
        return GS_OK;
    if (t->bytes < s->texh || !addr || addr > 0xFFFFFFul ||
        (addr & 0xFFFFu) + (uint32_t)(s->height - 1u) * s->pitch + s->width - 1u > 0xFFFFu)
        return GS_E_BADARG;     /* not one whole column; the view not within one bank from addr */
    job_of(&j, s, t, c, n, (uint32_t)addr);
    e = gs__gsr_walk(&j);
    if (posts)
        *posts = j.done;
    return e;
}
