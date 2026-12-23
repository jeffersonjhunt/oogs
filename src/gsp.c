/* gsp.c: OOGS's sprites (a shadow of the card's table, sent by VID_SPRITES the entries changed), their banks and
 * animations; tile layers, with a world scrolled across the card's map; and fonts (FNT_OPEN).
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_draw.h"

/* ---- sprites -------------------------------------------------------------------------------------------------- */

struct bank {
    uint16_t offset, step, count;   /* in 256-byte units, the first image; units an image; images */
    uint16_t bytes;                 /* an image's */
    uint8_t wcode, hcode, bpp;      /* the card's size codes (8, 16, 32, 64: 0-3) */
};

static uint8_t tab[GSP_SPRITES][8];     /* the shadow, in the card's layout */
static uint8_t lo = GSP_SPRITES, hi;    /* the entries changed since the last send: lo to hi, or none (lo > hi) */
static struct bank banks[GSP_BANKS];
static gss_surface *images;
static uint8_t sbank[GSP_SPRITES];      /* each sprite's bank, */
static uint16_t simage[GSP_SPRITES];    /* image, */
static const struct gsp_anim *anim[GSP_SPRITES];        /* animation, its place and its frames there */
static uint16_t apos[GSP_SPRITES], atick[GSP_SPRITES];
static uint8_t adone[GSP_SPRITES];
static gss_surface *layer_map[2];       /* the map of the tile layer GS made on each layer, or 0 */

void gs__sprites_freed(gss_surface *s)
{
    if (images == s)
        images = 0;
    if (layer_map[0] == s)
        layer_map[0] = 0;
    if (layer_map[1] == s)
        layer_map[1] = 0;
}

void gs__sprites_reset(void)
{
    unsigned n, i;

    for (n = 0; n < GSP_SPRITES; ++n) {
        for (i = 0; i < 8; ++i)
            tab[n][i] = 0;
        sbank[n] = 0;
        simage[n] = 0;
        anim[n] = 0;
        apos[n] = atick[n] = 0;
        adone[n] = 0;
    }
    for (i = 0; i < GSP_BANKS; ++i)
        banks[i].count = 0;
    lo = GSP_SPRITES;
    hi = 0;
    images = 0;
    layer_map[0] = layer_map[1] = 0;
}

/* The display taken afresh: OODOS's sprite table every entry off, no image surface. The shadow goes again whole at
 * the next send; the images are named again by gsp_images. */
void gs__sprites_opened(void)
{
    lo = 0;
    hi = GSP_SPRITES - 1u;
    images = 0;
}

static void changed(unsigned n)
{
    if (n < lo)
        lo = (uint8_t)n;
    if (n > hi)
        hi = (uint8_t)n;
}

static int size_code(unsigned v)
{
    switch (v) {
    case 8:
        return 0;
    case 16:
        return 1;
    case 32:
        return 2;
    case 64:
        return 3;
    }
    return -1;
}

unsigned gsp_bank(unsigned bank, unsigned offset, unsigned w, unsigned h, unsigned bpp, unsigned count,
                  unsigned *step)
{
    int wc = size_code(w), hc = size_code(h);
    struct bank *b;
    unsigned bytes, units;

    if (bank >= GSP_BANKS || wc < 0 || hc < 0 || (bpp != 4 && bpp != 8) || !count)
        return GS_E_BADARG;
    gs__draw_hooks();
    bytes = (unsigned)((unsigned long)w * h * bpp / 8u);
    units = (bytes + 255u) >> 8;
    if ((unsigned long)offset + (unsigned long)units * count > 0x8000ul)   /* (the entry's 15 bits) */
        return GS_E_BADARG;
    b = &banks[bank];
    b->offset = (uint16_t)offset;
    b->step = (uint16_t)units;
    b->count = (uint16_t)count;
    b->bytes = (uint16_t)bytes;
    b->wcode = (uint8_t)wc;
    b->hcode = (uint8_t)hc;
    b->bpp = (uint8_t)bpp;
    if (step)
        *step = units;
    return GS_OK;
}

unsigned gsp_images(gss_surface *s, unsigned flags)
{
    struct gs__vid_display d;
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if ((flags & ~GSP_FULL) || (s && !s->handle))
        return GS_E_BADARG;
    if (!gs__held)
        return GS_E_STATE;
    gs__draw_hooks();
    d.len = sizeof d;
    d.which = GS__VDW_SPRITES | GS__VDW_SPRIMG;
    d.flags = s ? (uint16_t)(GS__VDF_SPRITES | (flags & GSP_FULL ? GS__VDF_FULL : 0)) : 0;
    d.border = 0;               /* (not named: in range, as OODOS asks) */
    d.sprimg = s ? s->handle : 0;
    e = gs__hw->display(&d);
    if (!e)
        images = s;
    return e;
}

unsigned gsp_load(unsigned bank, unsigned first, unsigned count, const void *pixels)
{
    const struct bank *b;
    uint32_t base, at, from = (uint32_t)pixels;
    unsigned e, i;

    if (!gs__inited)
        return GS_E_INIT;
    if (bank >= GSP_BANKS || !banks[bank].count || !pixels)
        return GS_E_BADARG;
    b = &banks[bank];
    if ((unsigned long)first + count > b->count)
        return GS_E_BADARG;
    if (!images || !images->handle)
        return GS_E_STATE;
    if (((uint32_t)b->offset + (uint32_t)(first + count - 1u) * b->step) * 256u + b->bytes > images->bytes)
        return GS_E_BADARG;
    e = gss_lock(images, 0);
    if (e)
        return e;
    base = gss_addr(images, 0, 0);
    for (i = 0; i < count; ++i, from += b->bytes) {
        at = base + ((uint32_t)b->offset + (uint32_t)(first + i) * b->step) * 256u;
        gst_copy(at, from, b->bytes);
    }
    return gss_unlock(images);
}

/* Bytes 0-1 and 7 of sprite n's entry: its image and its size, from its bank. */
static void put_image(unsigned n)
{
    const struct bank *b = &banks[sbank[n]];
    unsigned at = b->offset + simage[n] * b->step;

    if (b->bpp == 8)
        at |= 0x8000u;
    tab[n][0] = (uint8_t)at;
    tab[n][1] = (uint8_t)(at >> 8);
    tab[n][7] = (uint8_t)((tab[n][7] & 0x0Fu) | b->wcode << 4 | b->hcode << 6);
    changed(n);
}

static void put_place(unsigned n, int x, int y)
{
    tab[n][2] = (uint8_t)x;
    tab[n][3] = (uint8_t)((tab[n][3] & 0x80u) | ((unsigned)x >> 8 & 3u));
    tab[n][4] = (uint8_t)y;
    tab[n][5] = (uint8_t)((unsigned)y >> 8 & 3u);
    changed(n);
}

static void put_attr(unsigned n, unsigned attr)
{
    tab[n][3] = (uint8_t)((tab[n][3] & 0x7Fu) | (attr & GSP_FULL ? 0x80u : 0));
    tab[n][6] = (uint8_t)attr;
    tab[n][7] = (uint8_t)((tab[n][7] & 0xF0u) | (attr >> 8 & 15u));
    changed(n);
}

#define ATTRS (0x0FFFu | GSP_FULL)

unsigned gsp_set(unsigned n, unsigned bank, unsigned image, int x, int y, unsigned attr)
{
    if (n >= GSP_SPRITES || bank >= GSP_BANKS || image >= banks[bank].count || (attr & ~ATTRS))
        return GS_E_BADARG;
    anim[n] = 0;
    sbank[n] = (uint8_t)bank;
    simage[n] = (uint16_t)image;
    put_image(n);
    put_place(n, x, y);
    put_attr(n, attr);
    return GS_OK;
}

unsigned gsp_move(unsigned n, int x, int y)
{
    if (n >= GSP_SPRITES)
        return GS_E_BADARG;
    put_place(n, x, y);
    return GS_OK;
}

unsigned gsp_image(unsigned n, unsigned image)
{
    if (n >= GSP_SPRITES || image >= banks[sbank[n]].count)
        return GS_E_BADARG;
    anim[n] = 0;
    simage[n] = (uint16_t)image;
    put_image(n);
    return GS_OK;
}

unsigned gsp_attr(unsigned n, unsigned attr)
{
    if (n >= GSP_SPRITES || (attr & ~ATTRS))
        return GS_E_BADARG;
    put_attr(n, attr);
    return GS_OK;
}

unsigned gsp_hide(unsigned n)
{
    if (n >= GSP_SPRITES)
        return GS_E_BADARG;
    tab[n][6] &= (uint8_t)~0x0Cu;
    changed(n);
    return GS_OK;
}

unsigned gsp_hide_all(void)
{
    unsigned n;

    for (n = 0; n < GSP_SPRITES; ++n) {
        anim[n] = 0;
        gsp_hide(n);
    }
    return GS_OK;
}

unsigned gsp_play(unsigned n, const struct gsp_anim *a)
{
    unsigned i;

    if (n >= GSP_SPRITES)
        return GS_E_BADARG;
    if (a) {
        if (a->len < sizeof *a || !a->images || !a->count || !a->ticks || (a->flags & ~GSP_LOOP))
            return GS_E_BADARG;
        for (i = 0; i < a->count; ++i)
            if (a->images[i] >= banks[sbank[n]].count)
                return GS_E_BADARG;
        simage[n] = a->images[0];
        put_image(n);
    }
    anim[n] = a;
    apos[n] = 0;
    atick[n] = 0;
    adone[n] = 0;
    return GS_OK;
}

unsigned gsp_playing(unsigned n)
{
    return n < GSP_SPRITES && anim[n] && !adone[n];
}

unsigned gsp_animate(unsigned frames)
{
    const struct gsp_anim *a;
    unsigned n, pos;
    unsigned long t;

    for (n = 0; n < GSP_SPRITES; ++n) {
        a = anim[n];
        if (!a || adone[n])
            continue;
        t = (unsigned long)atick[n] + frames;
        pos = apos[n];
        if (t >= a->ticks) {
            pos += (unsigned)(t / a->ticks);
            t %= a->ticks;
            if (pos >= a->count) {
                if (a->flags & GSP_LOOP) {
                    pos %= a->count;
                } else {
                    pos = a->count - 1u;
                    adone[n] = 1;
                }
            }
        }
        atick[n] = (uint16_t)t;
        if (pos != apos[n]) {
            apos[n] = (uint16_t)pos;
            simage[n] = a->images[pos];
            put_image(n);
        }
    }
    return GS_OK;
}

unsigned gsp_send(void)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    if (lo > hi)
        return GS_OK;
    e = gs__hw->sprites(lo, hi - lo + 1u, tab[lo]);
    if (!e) {
        lo = GSP_SPRITES;
        hi = 0;
    }
    return e;
}

unsigned gsp_flip(void)
{
    unsigned e = gsd_flip();

    return e ? e : gsp_send();
}

unsigned gsp_resend(void)
{
    lo = 0;
    hi = GSP_SPRITES - 1u;
    return GS_OK;
}

const uint8_t *gsp_entry(unsigned n)
{
    return n < GSP_SPRITES ? tab[n] : 0;
}

/* ---- tiles ---------------------------------------------------------------------------------------------------- */

#define TILE_FLAGS (GSP_T16 | GSP_T8BPP | GSP_MAPW64 | GSP_MAPH64)

/* `t` holds a map GS made, still the surface it made (not freed since, its record not another's). */
static int is_map(const struct gsp_tilemap *t)
{
    return t && t->len >= sizeof *t && t->map && gs__surf_gen(t->map) == t->gen;
}

unsigned gsp_tiles(struct gsp_tilemap *t, unsigned layer, gss_surface *tiles, unsigned flags)
{
    struct gsd_screen sc;
    struct gsd_layer l;
    gss_surface *map;
    unsigned cols, rows, e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!t || t->len < sizeof *t || layer > 1 || !tiles || gs__surf_gen(tiles) == GS__NO_GEN ||
        (flags & ~TILE_FLAGS))
        return GS_E_BADARG;
    sc.len = sizeof sc;
    e = gsd_info(&sc);
    if (e)
        return e;
    if (is_map(t) || (layer == 0 && sc.buffers))
        return GS_E_STATE;
    gs__draw_hooks();
    cols = flags & GSP_MAPW64 ? 64u : 32u;
    rows = flags & GSP_MAPH64 ? 64u : 32u;
    e = gss_alloc(cols * 2u, rows, GS_I8, GSS_CLEAR | (gs__caps.flags & GSC_BANK ? GSS_BANK : GSS_MAPPABLE), &map);
    if (e)
        return e;
    l.len = sizeof l;
    l.which = GSD_W_ON | GSD_W_CONFIG | GSD_W_MAP | GSD_W_TILE | GSD_W_SCROLL | GSD_W_PALOFS;
    l.on = 1;
    l.config = (uint16_t)(GSD_TILE | flags);
    l.map = map->handle;
    l.tile = tiles->handle;
    l.hscroll = 0;
    l.vscroll = 0;
    l.palofs = 0;
    e = gsd_layer(layer, &l);
    if (e) {
        gss_free(map);
        return e;
    }
    if (layer_map[layer])
        gss_free(layer_map[layer]);     /* (the layer's tile layer before: its record no longer a map) */
    layer_map[layer] = map;
    t->len = sizeof *t;
    t->layer = (uint16_t)layer;
    t->config = l.config;
    t->tile = flags & GSP_T16 ? 16u : 8u;
    t->cols = (uint16_t)cols;
    t->rows = (uint16_t)rows;
    t->view_w = sc.width / 2u;
    t->view_h = sc.height / 2u;
    t->map = map;
    t->tiles = tiles;
    t->world = 0;
    t->world_w = t->world_h = 0;
    t->col0 = t->row0 = 0;
    t->x = t->y = 0;
    t->gen = gs__surf_gen(map);
    return GS_OK;
}

unsigned gsp_tiles_free(struct gsp_tilemap *t)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!is_map(t))
        return GS_E_BADARG;
    e = gsd_show(t->layer, 0);
    if (!e) {
        if (layer_map[t->layer] == t->map)
            layer_map[t->layer] = 0;
        e = gss_free(t->map);
    }
    if (!e) {
        t->map = 0;
        t->world = 0;
    }
    return e;
}

/* An entry stored at map address `at`, the low byte first. */
static void store(uint32_t at, uint16_t entry)
{
    *(uint8_t *)at = (uint8_t)entry;
    *(uint8_t *)(at + 1u) = (uint8_t)(entry >> 8);
}

unsigned gsp_tile_put(struct gsp_tilemap *t, unsigned col, unsigned row, uint16_t entry)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!is_map(t) || col >= t->cols || row >= t->rows)
        return GS_E_BADARG;
    e = gss_lock(t->map, 0);
    if (e)
        return e;
    store(gss_addr(t->map, col * 2u, row), entry);
    return gss_unlock(t->map);
}

unsigned gsp_tile_rect(struct gsp_tilemap *t, unsigned col, unsigned row, unsigned w, unsigned h,
                       const uint16_t *entries, unsigned pitch)
{
    struct gs_rect r;

    if (!gs__inited)
        return GS_E_INIT;
    if (!is_map(t) || !w || !h || col + w > t->cols || row + h > t->rows || !entries)
        return GS_E_BADARG;
    r.x = (uint16_t)(col * 2u);
    r.y = (uint16_t)row;
    r.w = (uint16_t)(w * 2u);
    r.h = (uint16_t)h;
    return gst_upload(t->map, &r, entries, pitch * 2u);
}

unsigned gsp_tile_scroll(struct gsp_tilemap *t, unsigned x, unsigned y)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!is_map(t))
        return GS_E_BADARG;
    return gsd_scroll(t->layer, x % (t->cols * t->tile), y % (t->rows * t->tile));
}

/* The world's entry at column c, row r (entry 0 beyond its edges). */
static uint16_t world_at(const struct gsp_tilemap *t, unsigned c, unsigned r)
{
    uint32_t at;

    if (c >= t->world_w || r >= t->world_h)
        return 0;
    at = (uint32_t)t->world + ((uint32_t)r * t->world_w + c) * 2u;
    return (uint16_t)(*(const uint8_t *)at | *(const uint8_t *)(at + 1u) << 8);
}

/* World columns c0 to c1 - 1 of rows r0 to r1 - 1 put in the card's map, each where it wraps to. The map locked. */
static void put_world(const struct gsp_tilemap *t, unsigned c0, unsigned c1, unsigned r0, unsigned r1)
{
    uint32_t base = (uint32_t)t->map->addr;
    unsigned pitch = t->map->pitch;
    unsigned c, r;
    uint32_t row;

    for (r = r0; r < r1; ++r) {
        row = base + (uint32_t)(r % t->rows) * pitch;
        for (c = c0; c < c1; ++c)
            store(row + (c % t->cols) * 2u, world_at(t, c, r));
    }
}

unsigned gsp_world(struct gsp_tilemap *t, const uint16_t *world, unsigned w, unsigned h)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!is_map(t) || !world || !w || !h)
        return GS_E_BADARG;
    if (t->view_w / t->tile + 1u > t->cols || t->view_h / t->tile + 1u > t->rows)
        return GS_E_BADARG;     /* (a view one tile on from a tile's edge must fit in the map) */
    t->world = world;
    t->world_w = (uint16_t)w;
    t->world_h = (uint16_t)h;
    t->col0 = 0xFFFFu;          /* (nothing in the map yet: gsp_view fills it) */
    t->row0 = 0xFFFFu;
    return gsp_view(t, 0, 0);
}

/* The first of a window of n columns (or rows) that holds lo to hi, moved from `at` as little as it can be. */
static unsigned follow(unsigned at, unsigned lo, unsigned hi, unsigned n)
{
    if (lo < at)
        return lo;
    if (hi >= at + n)
        return hi - n + 1u;
    return at;
}

unsigned gsp_view(struct gsp_tilemap *t, unsigned x, unsigned y)
{
    unsigned ts, c0, r0, oc, or_, e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!is_map(t))
        return GS_E_BADARG;
    if (!t->world)
        return GS_E_STATE;
    ts = t->tile;
    oc = t->col0;
    or_ = t->row0;
    c0 = follow(oc == 0xFFFFu ? x / ts : oc, x / ts, (unsigned)(((unsigned long)x + t->view_w - 1u) / ts), t->cols);
    r0 = follow(or_ == 0xFFFFu ? y / ts : or_, y / ts, (unsigned)(((unsigned long)y + t->view_h - 1u) / ts),
                t->rows);
    if (c0 != oc || r0 != or_) {
        e = gss_lock(t->map, 0);
        if (e)
            return e;
        if (oc == 0xFFFFu || (c0 > oc ? c0 - oc : oc - c0) >= t->cols ||
            (r0 > or_ ? r0 - or_ : or_ - r0) >= t->rows) {
            put_world(t, c0, c0 + t->cols, r0, r0 + t->rows);           /* a jump: the whole map */
        } else {
            if (c0 > oc)                                                /* the columns come in at the right */
                put_world(t, oc + t->cols, c0 + t->cols, r0, r0 + t->rows);
            else if (c0 < oc)                                           /* at the left */
                put_world(t, c0, oc, r0, r0 + t->rows);
            if (r0 > or_)                                               /* the rows at the bottom */
                put_world(t, c0, c0 + t->cols, or_ + t->rows, r0 + t->rows);
            else if (r0 < or_)                                          /* at the top */
                put_world(t, c0, c0 + t->cols, r0, or_);
        }
        e = gss_unlock(t->map);
        if (e)
            return e;
        t->col0 = (uint16_t)c0;
        t->row0 = (uint16_t)r0;
    }
    t->x = (uint16_t)x;
    t->y = (uint16_t)y;
    return gsp_tile_scroll(t, x, y);
}

/* ---- fonts ---------------------------------------------------------------------------------------------------- */

unsigned gsp_font_open(const char *name, unsigned w, unsigned h, struct gsp_font *f)
{
    struct gs__fnt_open b;
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!name || !f || f->len < sizeof *f)
        return GS_E_BADARG;
    if (w > 8u || h > 16u)
        return GS_E_UNSUPP;     /* (as OODOS says it of a cell a text layer can't hold) */
    b.name = name;
    b.width = (uint8_t)w;
    b.height = (uint8_t)h;
    b.font = 0;
    b.fwidth = b.fheight = 0;
    b.flags = 0;
    e = gs__hw->font_open(&b);
    if (e)
        return e;
    f->len = sizeof *f;
    f->handle = b.font;
    f->width = b.fwidth;
    f->height = b.fheight;
    return GS_OK;
}

unsigned gsp_font_close(struct gsp_font *f)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!f || f->len < sizeof *f)
        return GS_E_BADARG;
    if (!f->handle)
        return GS_OK;           /* (the console's) */
    e = gs__hw->font_close(f->handle);
    if (!e)
        f->handle = 0;
    return e;
}

void gsp_font_console(struct gsp_font *f)
{
    f->len = sizeof *f;
    f->handle = 0;
    f->width = 8;
    f->height = 16;
}

unsigned gsp_text_width(const struct gsp_font *f, const char *s)
{
    unsigned n = 0;

    (void)f;                    /* (the card draws every font's characters 8 apart) */
    if (s)
        while (s[n])
            ++n;
    return n * 8u;
}
