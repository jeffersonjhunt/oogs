/* gsd.c: OOGS's display: the screen mode (OODOS's VID_OPEN and VID_SCREEN), the frame buffers on layer 0 and the
 * flip (VID_LAYER's MAP, taken by the card at the next vertical blank, and the card's VSYNC waited for), the palette
 * and fades (VID_PALSET), the two layers, the border.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

uint8_t gs__held;
uint16_t gs__width, gs__height;

static uint16_t mode, refresh, config, interval = 1;
static uint8_t nbuf, front, back;
static gss_surface *buf[3];
static struct gs__vid_layer shadow[2];  /* each layer as GS last set it: what a call doesn't change is sent as it was */

/* ---- modes ------------------------------------------------------------------------------------------------------ */

static unsigned vid_mode(unsigned index, struct gs__vid_mode *m)
{
    m->len = sizeof *m;
    m->index = (uint16_t)index;
    return oodos_callp(GS__VID_MODE, m);
}

unsigned gsd_modeinfo(unsigned index, struct gsd_modeinfo *m)
{
    struct gs__vid_mode v;
    struct gsd_modeinfo r;
    const uint8_t *from = (const uint8_t *)&r;
    uint8_t *to = (uint8_t *)m;
    unsigned e, n, i;

    if (m->len < 2)
        return GS_E_BADARG;
    e = vid_mode(index, &v);
    if (e)
        return e;
    r.len = sizeof r;
    r.index = v.index;
    r.count = v.count;
    r.width = v.width;
    r.height = v.height;
    r.refresh = v.refresh;
    n = m->len < sizeof r ? m->len : sizeof r;
    for (i = 2; i < n; ++i)
        to[i] = from[i];
    m->len = (uint16_t)n;
    return GS_OK;
}

/* The card's mode of `w` x `h` (0 x 0: its first): its index, or -1. */
static int find_mode(unsigned w, unsigned h)
{
    struct gs__vid_mode v;
    unsigned i, n = 1;

    if (!w && !h)
        return 0;
    for (i = 0; i < n; ++i) {
        if (vid_mode(i, &v))
            return -1;
        n = v.count;
        if (v.width == w && v.height == h)
            return (int)i;
    }
    return -1;
}

static void clear_layers(void)
{
    uint8_t *p = (uint8_t *)shadow;
    unsigned i;

    for (i = 0; i < sizeof shadow; ++i)
        p[i] = 0;
    shadow[1].layer = 1;
}

unsigned gsd_mode(unsigned width, unsigned height)
{
    struct gs__vid_mode v;
    int m;
    unsigned e, opened = 0;

    if (!gs__inited)
        return GS_E_INIT;
    m = find_mode(width, height);
    if (m < 0)
        return GS_E_NOMODE;
    if (!gs__held) {
        e = gs__hw->open((unsigned)m);
        if (e)
            return e;
        gs__held = 1;
        opened = 1;
        clear_layers();
    } else {
        gs__frames_drop();
        e = gs__hw->screen((unsigned)m);
        if (e)
            return e;
    }
    e = vid_mode(GS__VSM_CURRENT, &v);
    if (!e) {
        mode = v.screen;
        gs__width = v.width;
        gs__height = v.height;
        refresh = v.refresh;
        gsi_mouse_area(gs__width, gs__height);
    }
    if (opened && gs__hooks.opened)
        gs__hooks.opened();
    return e;
}

/* ---- layers ----------------------------------------------------------------------------------------------------- */

static unsigned set_layer(unsigned layer, unsigned which)
{
    struct gs__vid_layer *l = &shadow[layer];

    l->len = sizeof *l;
    l->layer = (uint16_t)layer;
    l->which = (uint16_t)which;
    return gs__hw->layer(l);
}

/* The bytes of the program's record up to its len, the rest 0 (a field past its len is one its program didn't know,
 * and a `which` bit naming it is dropped: an older record changes only what it holds). */
static unsigned take_layer(const struct gsd_layer *in, struct gsd_layer *l)
{
    const uint8_t *from = (const uint8_t *)in;
    uint8_t *to = (uint8_t *)l;
    unsigned n, i, w;

    if (in->len < 4)
        return GS_E_BADARG;     /* (no room for `which`) */
    n = in->len < sizeof *l ? in->len : sizeof *l;
    for (i = 0; i < sizeof *l; ++i)
        to[i] = i < n ? from[i] : 0;
    w = GSD_W_ON | GSD_W_CONFIG | GSD_W_MAP | GSD_W_TILE | GSD_W_SCROLL | GSD_W_PALOFS;
    if (n < 6)
        w &= ~GSD_W_ON;
    if (n < 8)
        w &= ~GSD_W_CONFIG;
    if (n < 10)
        w &= ~GSD_W_MAP;
    if (n < 12)
        w &= ~GSD_W_TILE;
    if (n < 16)
        w &= ~GSD_W_SCROLL;
    if (n < 18)
        w &= ~GSD_W_PALOFS;
    l->which &= (uint16_t)w;
    return GS_OK;
}

unsigned gsd_layer(unsigned layer, const struct gsd_layer *in)
{
    struct gsd_layer l;
    struct gs__vid_layer was;
    struct gs__vid_layer *s;
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (layer > 1)
        return GS_E_BADARG;
    e = take_layer(in, &l);
    if (e)
        return e;
    if (!gs__held)
        return GS_E_STATE;
    s = &shadow[layer];
    was = *s;
    if (l.which & GSD_W_ON)
        s->flags = l.on ? 1 : 0;
    if (l.which & GSD_W_CONFIG)
        s->config = l.config;
    if (l.which & GSD_W_MAP)
        s->map = l.map;
    if (l.which & GSD_W_TILE)
        s->tile = l.tile;
    if (l.which & GSD_W_SCROLL) {
        s->hscroll = l.hscroll;
        s->vscroll = l.vscroll;
    }
    if (l.which & GSD_W_PALOFS)
        s->palofs = l.palofs;
    e = set_layer(layer, l.which);
    if (e)
        *s = was;               /* (OODOS changed nothing) */
    return e;
}

unsigned gsd_scroll(unsigned layer, unsigned hscroll, unsigned vscroll)
{
    struct gsd_layer l;

    l.len = sizeof l;
    l.which = GSD_W_SCROLL;
    l.hscroll = (uint16_t)hscroll;
    l.vscroll = (uint16_t)vscroll;
    return gsd_layer(layer, &l);
}

unsigned gsd_show(unsigned layer, unsigned on)
{
    struct gsd_layer l;

    l.len = sizeof l;
    l.which = GSD_W_ON;
    l.on = (uint16_t)on;
    return gsd_layer(layer, &l);
}

unsigned gsd_border(unsigned entry)
{
    struct gs__vid_display d;

    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    d.len = sizeof d;
    d.which = GS__VDW_BORDER;
    d.flags = 0;
    d.border = (uint16_t)entry;
    d.sprimg = 0;
    return gs__hw->display(&d);
}

/* ---- the frame buffers and the flip ----------------------------------------------------------------------------- */

/* The frame buffers freed, layer 0 turned off and naming nothing first, so the layer never names a freed handle
 * (which the next VID_ALLOC may give again, to a surface the program didn't mean to show). */
void gs__frames_drop(void)
{
    struct gs__vid_layer was;

    if (!nbuf)
        return;
    if (gs__held) {
        was = shadow[0];
        shadow[0].flags = 0;
        shadow[0].map = 0;
        if (set_layer(0, GSD_W_ON | GSD_W_MAP))
            shadow[0] = was;
    }
    gs__surf_free_frames();
    nbuf = 0;
}

void gs__display_reset(void)
{
    interval = 1;
}

unsigned gsd_buffers(unsigned count, unsigned width, unsigned height, unsigned format)
{
    struct gs__vid_layer was;
    unsigned cfg, flags, e, i, h;

    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    if (count < 1 || count > 3)
        return GS_E_BADARG;
    if (!width && !height) {
        width = gs__width;
        height = gs__height;
    }
    h = height;
    if (width == gs__width && height == gs__height) {
        if (format == GS_I8)
            cfg = GSD_BITMAP640;
        else if (format == GS_I1)
            cfg = GSD_MONO;
        else if (format == GS_RGB444)
            cfg = GSD_DIRECT640;
        else
            return GS_E_FORMAT;
    } else if (format == GS_I8 && width == 320 && (height == 200 || height == 240) &&
               (gs__caps.flags & GSC_WIDE256)) {
        cfg = GSD_BITMAP256 | GSD_CF_WIDE;
        h = 240;                /* (the layer reads 240 rows: a 200-row frame has 40 more, entry 0) */
    } else if (format == GS_I8 && width == 256 && height == 240) {
        cfg = GSD_BITMAP256;
    } else if (format == GS_I4 && width == 512 && height == 480) {
        cfg = GSD_BITMAP512;
    } else {
        return GS_E_FORMAT;
    }

    gs__frames_drop();
    flags = GSS_CLEAR | GSS_FRAME;
    if ((gs__caps.flags & GSC_BANK) && format == GS_I8 && (uint32_t)width * height <= 0x10000ul)
        flags |= GSS_BANK;      /* (its rows asked for in one bank: a C pointer reaches them all) */
    for (i = 0; i < count; ++i) {
        e = gs__surf_alloc(width, h, format, flags, &buf[i]);
        if (e) {
            gs__surf_free_frames();
            return e;
        }
    }
    nbuf = (uint8_t)count;
    front = 0;
    back = (uint8_t)(count > 1);
    config = (uint16_t)cfg;

    was = shadow[0];
    shadow[0].flags = 1;
    shadow[0].config = (uint16_t)cfg;
    shadow[0].map = buf[0]->handle;
    shadow[0].hscroll = shadow[0].vscroll = 0;
    shadow[0].palofs = 0;
    e = set_layer(0, GSD_W_ON | GSD_W_CONFIG | GSD_W_MAP | GSD_W_SCROLL | GSD_W_PALOFS);
    if (e) {
        shadow[0] = was;        /* (OODOS changed nothing: the layer as it was, off and naming nothing) */
        gs__surf_free_frames();
        nbuf = 0;
    }
    return e;
}

gss_surface *gsd_front(void)
{
    return nbuf ? buf[front] : 0;
}

gss_surface *gsd_back(void)
{
    return nbuf ? buf[back] : 0;
}

unsigned gsd_interval(unsigned n)
{
    interval = (uint16_t)n;
    return GS_OK;
}

unsigned gsd_vsync(void)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    if (gs__caps.flags & GSC_DRAW)
        return gs__hw->vsync();
    /* (no VSYNC on the card: a frame's time by the clock) */
    gsi_sleep(refresh ? (unsigned)(100000ul / refresh) : 17u);
    return GS_OK;
}

unsigned gsd_flip(void)
{
    gss_surface *b;
    unsigned e, n;

    if (!gs__inited)
        return GS_E_INIT;
    if (!nbuf)
        return GS_E_STATE;
    b = buf[back];
    while (b->locks)
        gss_unlock(b);
    /* Out of the aperture before it is shown: the card keeps a shown surface's aperture room until the layer lets
     * it go, so a buffer shown from there would leave the next back buffer no room to be locked into. */
    if (nbuf > 1 && (b->flags & GSS_MAPPED))
        gs__surf_unmap(b);
    gs__pace_wait();
    if (nbuf > 1) {
        n = shadow[0].map;
        shadow[0].map = b->handle;
        e = set_layer(0, GSD_W_MAP);
        if (e) {
            shadow[0].map = (uint16_t)n;
            return e;
        }
    }
    for (n = 0; n < interval; ++n) {
        e = gsd_vsync();
        if (e)
            return e;
    }
    if (nbuf > 1) {
        front = back;
        back = (uint8_t)((back + 1) % nbuf);
    }
    ++gs__frames;
    return GS_OK;
}

/* ---- the palette ------------------------------------------------------------------------------------------------ */

static unsigned palette(unsigned fn, unsigned first, unsigned count, const void *rgb)
{
    struct gs__vid_range r;

    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    r.len = sizeof r;
    r.first = (uint16_t)first;
    r.count = (uint16_t)count;
    r.buf = rgb;
    return fn == GS__VID_PALSET ? gs__hw->palset(&r) : gs__hw->palget(&r);
}

unsigned gsd_palette(unsigned first, unsigned count, const uint16_t *rgb)
{
    return palette(GS__VID_PALSET, first, count, rgb);
}

unsigned gsd_palette_get(unsigned first, unsigned count, uint16_t *rgb)
{
    return palette(GS__VID_PALGET, first, count, rgb);
}

#define CHUNK 16u

static unsigned to4(unsigned v)
{
    return (v * 15u + 127u) / 255u;
}

unsigned gsd_palette24(unsigned first, unsigned count, const uint8_t *rgb)
{
    uint16_t w[CHUNK];
    unsigned i, n, e;

    if (!count || first + count > 256)
        return GS_E_BADARG;
    while (count) {
        n = count < CHUNK ? count : CHUNK;
        for (i = 0; i < n; ++i, rgb += 3)
            w[i] = (uint16_t)(to4(rgb[0]) << 8 | to4(rgb[1]) << 4 | to4(rgb[2]));
        e = palette(GS__VID_PALSET, first, n, w);
        if (e)
            return e;
        first += n;
        count -= n;
    }
    return GS_OK;
}

unsigned gsd_fade(unsigned first, unsigned count, const uint16_t *from, const uint16_t *to, unsigned level)
{
    uint16_t w[CHUNK];
    unsigned i, n, e, k, f, t, c, sh;

    if (level > 256 || !count || first + count > 256)
        return GS_E_BADARG;
    while (count) {
        n = count < CHUNK ? count : CHUNK;
        for (i = 0; i < n; ++i) {
            c = 0;
            for (sh = 0; sh <= 8; sh += 4) {
                f = (from[i] >> sh) & 15u;
                t = (to[i] >> sh) & 15u;
                k = (f * (256u - level) + t * level + 128u) >> 8;
                c |= k << sh;
            }
            w[i] = (uint16_t)c;
        }
        e = palette(GS__VID_PALSET, first, n, w);
        if (e)
            return e;
        from += n;
        to += n;
        first += n;
        count -= n;
    }
    return GS_OK;
}

/* ---- the screen, and the close --------------------------------------------------------------------------------- */

unsigned gsd_info(struct gsd_screen *s)
{
    struct gsd_screen r;
    const uint8_t *from = (const uint8_t *)&r;
    uint8_t *to = (uint8_t *)s;
    unsigned n, i;

    if (!gs__inited)
        return GS_E_INIT;
    if (s->len < 2)
        return GS_E_BADARG;
    if (!gs__held)
        return GS_E_STATE;
    r.len = sizeof r;
    r.mode = mode;
    r.width = gs__width;
    r.height = gs__height;
    r.refresh = refresh;
    r.buffers = nbuf;
    r.config = nbuf ? config : 0;
    r.interval = interval;
    n = s->len < sizeof r ? s->len : sizeof r;
    for (i = 2; i < n; ++i)
        to[i] = from[i];
    s->len = (uint16_t)n;
    return GS_OK;
}

unsigned gsd_close(void)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    gs__frames_drop();          /* (while the display is held: OODOS frees a surface only then) */
    e = gs__hw->close();
    gs__held = 0;
    gs__surf_unmapped_all();
    clear_layers();
    return e;
}
