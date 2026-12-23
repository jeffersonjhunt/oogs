/* gsl.c: OOGS's draw lists: the card's draw commands queued in a buffer, in the form VID_DRAW takes their arguments,
 * and sent at gsl_submit. Fills, copies and blits are clipped here, so that a negative coordinate draws what lies
 * inside; lines and text the card clips itself.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_draw.h"

/* ---- the hardware layer's drawing entries: OODOS's calls ---------------------------------------------------- */

static unsigned hw_draw(unsigned op, const void *args, unsigned arglen)
{
    struct {
        uint16_t len, op, arglen;
        const void *args;
    } b;

    b.len = GS__VID_DRAW_SIZE;
    b.op = (uint16_t)op;
    b.arglen = (uint16_t)arglen;
    b.args = args;
    return oodos_callp(GS__VID_DRAW, &b);
}

static unsigned hw_sprites(unsigned first, unsigned count, const void *entries)
{
    struct gs__vid_sprites b;

    b.len = sizeof b;
    b.first = (uint16_t)first;
    b.count = (uint16_t)count;
    b.buf = entries;
    return oodos_callp(GS__VID_SPRITES, &b);
}

static unsigned hw_font_open(struct gs__fnt_open *b)
{
    b->len = sizeof *b;
    return oodos_callp(GS__FNT_OPEN, b);
}

static unsigned hw_font_close(unsigned font)
{
    return oodos_call(GS__FNT_CLOSE, font);
}

/* No batched call on today's OODOS (O2, oodos issue 200): batch and sync are 0, and a list goes a command at a
 * time. */
static const struct gs__hw_draw hwd_oodos = {
    hw_draw, 0, 0, hw_sprites, hw_font_open, hw_font_close
};
const struct gs__hw_draw *gs__hwd = &hwd_oodos;

/* ---- the lists ---------------------------------------------------------------------------------------------- */

#define OWN_SIZE 1024u

static uint8_t own_buf[OWN_SIZE];
static struct gsl_list own;
static struct gsl_list *cur;
static unsigned fail;           /* why room() gave none */

static struct gsl_list *list(void)
{
    if (!cur) {
        own.len = sizeof own;
        own.size = OWN_SIZE;
        own.buf = own_buf;
        cur = &own;
    }
    return cur;
}

unsigned gsl_init(struct gsl_list *l, void *buf, unsigned size, unsigned flags)
{
    if (!l || !buf || size < 16u || (flags & ~GSL_KEEP))
        return GS_E_BADARG;
    l->len = sizeof *l;
    l->size = (uint16_t)size;
    l->used = 0;
    l->count = 0;
    l->flags = (uint16_t)flags;
    l->error = 0;
    l->target = 0;
    l->buf = (uint8_t *)buf;
    return GS_OK;
}

unsigned gsl_select(struct gsl_list *l)
{
    if (l && l->len != sizeof *l)
        return GS_E_BADARG;     /* (not made by gsl_init) */
    list();
    cur = l ? l : &own;
    return GS_OK;
}

struct gsl_list *gsl_current(void)
{
    return list();
}

unsigned gsl_target(gss_surface *s)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    if (!s)
        s = gsd_back();
    if (!s || !s->handle)
        return GS_E_STATE;
    list()->target = s;
    return GS_OK;
}

unsigned gsl_begin(gss_surface *s)
{
    unsigned e = gsl_target(s);

    if (e)
        return e;
    cur->used = 0;
    cur->count = 0;
    cur->error = 0;
    return GS_OK;
}

/* The list's first error kept; `e` returned. */
static unsigned note(unsigned e)
{
    if (e && !cur->error)
        cur->error = (uint16_t)e;
    return e;
}

/* Every command of list `l`, in order; the first refusal stops it. */
static unsigned send(const struct gsl_list *l, unsigned flags)
{
    const uint8_t *p = l->buf;
    const uint8_t *end = p + l->used;
    unsigned e;

    if (!l->used)
        return GS_OK;
    if (gs__hwd->batch)
        return gs__hwd->batch(l->buf, l->used, l->count, flags);
    while (p < end) {
        e = gs__hwd->draw(p[0], p + GS__CMD_HEAD, p[1]);
        if (e)
            return e;
        p += GS__CMD_HEAD + p[1];
    }
    return GS_OK;
}

/* Room in the list for a command of `n` bytes of arguments: where its arguments go, its head written; 0 when there
 * is none (the error kept). A list that is full is sent and emptied first, but for a GSL_KEEP list. */
static uint8_t *room(unsigned op, unsigned n)
{
    struct gsl_list *l = cur;
    uint8_t *p;

    fail = GS_OK;
    if ((unsigned)l->used + GS__CMD_HEAD + n > l->size) {
        if ((l->flags & GSL_KEEP) || GS__CMD_HEAD + n > l->size) {
            fail = note(GS_E_FULL);
            return 0;
        }
        note(gs__caps.flags & GSC_DRAW ? send(l, GSL_WAIT) : GS_E_UNSUPP);
        l->used = 0;
        l->count = 0;
    }
    p = l->buf + l->used;
    p[0] = (uint8_t)op;
    p[1] = (uint8_t)n;
    l->used += (uint16_t)(GS__CMD_HEAD + n);
    ++l->count;
    return p + GS__CMD_HEAD;
}

/* A queue call's checks: GS up, a list begun, every surface named not locked. */
static unsigned ready(const gss_surface *src)
{
    if (!gs__inited)
        return GS_E_INIT;
    list();
    if (!cur->target || !cur->target->handle)
        return note(GS_E_STATE);
    if (cur->target->locks || (src && src->locks))
        return note(GS_E_STATE);
    if (src && !src->handle)
        return note(GS_E_BADARG);
    return GS_OK;
}

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

/* A rectangle clipped to 0, 0, cw, ch: 0 when nothing is left. */
static int clip(long *x, long *y, long *w, long *h, unsigned cw, unsigned ch)
{
    if (*x < 0) {
        *w += *x;
        *x = 0;
    }
    if (*y < 0) {
        *h += *y;
        *y = 0;
    }
    if (*x + *w > (long)cw)
        *w = (long)cw - *x;
    if (*y + *h > (long)ch)
        *h = (long)ch - *y;
    return *w > 0 && *h > 0;
}

unsigned gsl_fill(int x, int y, unsigned w, unsigned h, unsigned value)
{
    long cx = x, cy = y, cw = w, ch = h;
    const gss_surface *t;
    uint8_t *p;
    unsigned e = ready(0);

    if (e)
        return e;
    t = cur->target;
    if (!clip(&cx, &cy, &cw, &ch, t->width, t->height))
        return GS_OK;
    p = room(GS__VOP_FILL, 12);
    if (!p)
        return fail;
    put16(p, t->handle);
    put16(p + 2, (unsigned)cx);
    put16(p + 4, (unsigned)cy);
    put16(p + 6, (unsigned)cw);
    put16(p + 8, (unsigned)ch);
    put16(p + 10, value);
    return GS_OK;
}

unsigned gsl_clear(unsigned value)
{
    unsigned e = ready(0);

    if (e)
        return e;
    return gsl_fill(0, 0, cur->target->width, cur->target->height, value);
}

unsigned gsl_rect(int x, int y, unsigned w, unsigned h, unsigned value)
{
    unsigned e = ready(0);

    if (e || !w || !h)
        return e;
    e = gsl_fill(x, y, w, 1, value);
    if (!e && h > 1)
        e = gsl_fill(x, y + (int)h - 1, w, 1, value);
    if (!e && h > 2) {
        e = gsl_fill(x, y + 1, 1, h - 2, value);
        if (!e && w > 1)
            e = gsl_fill(x + (int)w - 1, y + 1, 1, h - 2, value);
    }
    return e;
}

unsigned gsl_line(int x0, int y0, int x1, int y1, unsigned value)
{
    uint8_t *p;
    unsigned e = ready(0);

    if (e)
        return e;
    p = room(GS__VOP_LINE, 12);
    if (!p)
        return fail;
    put16(p, cur->target->handle);
    put16(p + 2, (unsigned)x0);
    put16(p + 4, (unsigned)y0);
    put16(p + 6, (unsigned)x1);
    put16(p + 8, (unsigned)y1);
    put16(p + 10, value);
    return GS_OK;
}

/* COPY's and BLIT's arguments, clipped to both surfaces: 0 when nothing is left. */
static uint8_t *copy_args(unsigned op, unsigned n, const gss_surface *src, const struct gs_rect *r, int x, int y)
{
    const gss_surface *t = cur->target;
    long sx = r->x, sy = r->y, w = r->w, h = r->h;
    long dx = x, dy = y;
    uint8_t *p;

    fail = GS_OK;
    if (!clip(&sx, &sy, &w, &h, src->width, src->height))
        return 0;
    dx += sx - (long)r->x;      /* (what the source's clip cut off its left and top moves the destination on) */
    dy += sy - (long)r->y;
    if (dx < 0) {
        sx -= dx;
        w += dx;
        dx = 0;
    }
    if (dy < 0) {
        sy -= dy;
        h += dy;
        dy = 0;
    }
    if (dx + w > (long)t->width)
        w = (long)t->width - dx;
    if (dy + h > (long)t->height)
        h = (long)t->height - dy;
    if (w <= 0 || h <= 0)
        return 0;
    p = room(op, n);
    if (!p)
        return 0;
    put16(p, src->handle);
    put16(p + 2, (unsigned)sx);
    put16(p + 4, (unsigned)sy);
    put16(p + 6, t->handle);
    put16(p + 8, (unsigned)dx);
    put16(p + 10, (unsigned)dy);
    put16(p + 12, (unsigned)w);
    put16(p + 14, (unsigned)h);
    return p;
}

unsigned gsl_copy(gss_surface *src, const struct gs_rect *r, int x, int y)
{
    unsigned e;

    if (!src || !r)
        return GS_E_BADARG;
    e = ready(src);
    if (e)
        return e;
    copy_args(GS__VOP_COPY, 16, src, r, x, y);
    return fail;
}

unsigned gsl_blit(gss_surface *src, const struct gs_rect *r, int x, int y, unsigned flags, unsigned key,
                  unsigned fg, unsigned bg)
{
    uint8_t *p;
    unsigned e;

    if (!src || !r || (flags & ~0x0Fu))
        return GS_E_BADARG;
    e = ready(src);
    if (e)
        return e;
    p = copy_args(GS__VOP_BLIT, 24, src, r, x, y);
    if (p) {
        p[16] = (uint8_t)flags;
        p[17] = 0;
        put16(p + 18, key);
        put16(p + 20, fg);
        put16(p + 22, bg);
    }
    return fail;
}

unsigned gsl_keyed(gss_surface *src, const struct gs_rect *r, int x, int y, unsigned key)
{
    return gsl_blit(src, r, x, y, GSL_COPY | GSL_KEY, key, 0, 0);
}

unsigned gsl_textn(int x, int y, const struct gsp_font *font, unsigned fg, unsigned bg, unsigned flags,
                   const char *s, unsigned n)
{
    unsigned handle = font ? font->handle : 0;
    unsigned height = font ? font->height : 16;
    unsigned k, i;
    uint8_t *p;
    unsigned e;

    if ((flags & ~GSL_TRANSP) || (n && !s))
        return GS_E_BADARG;
    e = ready(0);
    if (e)
        return e;
    while (n) {
        k = n < GS__TEXT_MAX ? n : GS__TEXT_MAX;
        p = room(GS__VOP_TEXT, 15 + k);
        if (!p)
            return fail;
        put16(p, cur->target->handle);
        put16(p + 2, (unsigned)x);
        put16(p + 4, (unsigned)y);
        put16(p + 6, handle);
        p[8] = (uint8_t)height;
        p[9] = (uint8_t)flags;  /* (bits 7-3 0: each character 8 across) */
        put16(p + 10, fg);
        put16(p + 12, bg);
        p[14] = (uint8_t)k;
        for (i = 0; i < k; ++i)
            p[15 + i] = (uint8_t)s[i];
        s += k;
        n -= k;
        x += (int)(k * 8u);
    }
    return GS_OK;
}

unsigned gsl_text(int x, int y, const struct gsp_font *font, unsigned fg, unsigned bg, unsigned flags,
                  const char *s)
{
    unsigned n = 0;

    if (!s)
        return GS_E_BADARG;
    while (s[n])
        ++n;
    return gsl_textn(x, y, font, fg, bg, flags, s, n);
}

unsigned gsl_vsync(void)
{
    unsigned e = ready(0);

    if (e)
        return e;
    return room(GS__VOP_VSYNC, 0) ? GS_OK : fail;
}

unsigned gsl_submit(unsigned flags)
{
    unsigned e;
    struct gsl_list *l;

    if (!gs__inited)
        return GS_E_INIT;
    if (flags & ~GSL_NOWAIT)
        return GS_E_BADARG;
    l = list();
    if (!gs__held)
        e = GS_E_STATE;
    else if (!(gs__caps.flags & GSC_DRAW))
        e = GS_E_UNSUPP;
    else
        e = send(l, flags);
    if (l->error)
        e = l->error;
    l->error = 0;
    if (!(l->flags & GSL_KEEP)) {
        l->used = 0;
        l->count = 0;
    }
    return e;
}

unsigned gsl_wait(void)
{
    if (!gs__inited)
        return GS_E_INIT;
    return gs__hwd->sync ? gs__hwd->sync() : GS_OK;
}
