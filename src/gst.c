/* gst.c: OOGS's transfers (gs/gst.h): a rectangle between the program's memory and a surface, by DMA (OODOS's
 * VID_WRITE and VID_READ, video interface 6) or through the aperture, a row at a time by gst_copy (copy.s); and a
 * surface's bytes from a file by DMA (VID_FLOAD).
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

#define AP_START 0xF00000ul     /* the aperture's first byte: VID_WRITE's memory must lie below it */

static uint8_t path_;           /* GST_ */
static uint8_t no_rect;         /* GST_AUTO: the card refused a rectangle (E_UNSUPP) once; the aperture since */

void gs__xfer_reset(void)
{
    path_ = GST_AUTO;
    no_rect = 0;
}

unsigned gst_path(unsigned path)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (path > GST_DMA)
        return GS_E_BADARG;
    path_ = (uint8_t)path;
    return GS_OK;
}

/* `s` one of GS's surfaces now. */
static int surface(const gss_surface *s)
{
    return s && s->handle && gs__surf_find(s->handle) == s;
}

/* The bytes of `r`'s rows on `s`, or 0 if the rectangle isn't inside the surface on whole bytes. */
static unsigned row_bytes(const gss_surface *s, const struct gs_rect *r)
{
    if (!r->w || !r->h || (uint32_t)r->x + r->w > s->width || (uint32_t)r->y + r->h > s->height)
        return 0;
    switch (s->format) {
    case GS_I1:
        return (r->x & 7) || (r->w & 7) ? 0 : r->w >> 3;
    case GS_I4:
        return (r->x & 1) || (r->w & 1) ? 0 : r->w >> 1;
    case GS_RGB444:
        return r->w << 1;
    default:
        return r->w;
    }
}

/* Through the aperture: the surface locked, a row at a time by gst_copy. */
static unsigned by_aperture(gss_surface *s, const struct gs_rect *r, uint32_t mem, unsigned n, unsigned pitch, int up)
{
    unsigned row, e;
    uint32_t card;

    e = gss_lock(s, 0);
    if (e)
        return e;
    for (row = 0; row < r->h; ++row, mem += pitch) {
        card = gss_addr(s, r->x, r->y + row);
        if (up)
            gst_copy(card, mem, n);
        else
            gst_copy(mem, card, n);
    }
    return gss_unlock(s);
}

/* After a DMA call on `s`: the card took it out of the aperture once the transfer opened, so it is out on success,
 * and after a failure part way. After a refusal before the open it may still be mapped: GS unmaps it, so that what
 * GS believes of the aperture's room is so either way (VID_UNMAP of one already out is refused, and harmless). */
static void dma_done(gss_surface *s, unsigned e)
{
    if (e)
        gs__surf_unmap(s);
    s->flags &= (uint16_t)~GSS_MAPPED;
}

/* By DMA: one VID_WRITE or VID_READ for packed rows, else one a row. The surface out of the aperture after. */
static unsigned by_dma(gss_surface *s, const struct gs_rect *r, uint32_t mem, unsigned n, unsigned pitch, int up)
{
    struct gs__vid_rect b;
    unsigned row, e = GS_OK;

    b.len = sizeof b;
    b.surf = s->handle;
    b.flags = 0;
    b.x = r->x;
    b.w = r->w;
    if (pitch == n) {
        b.y = r->y;
        b.h = r->h;
        b.buf = mem;
        e = up ? gs__hw->write(&b) : gs__hw->read(&b);
    } else {
        b.h = 1;
        for (row = 0; row < r->h && !e; ++row, mem += pitch) {
            b.y = (uint16_t)(r->y + row);
            b.buf = mem;
            e = up ? gs__hw->write(&b) : gs__hw->read(&b);
        }
    }
    dma_done(s, e);
    return e;
}

static unsigned transfer(gss_surface *s, const struct gs_rect *r, uint32_t mem, unsigned pitch, int up)
{
    unsigned n, e;
    uint32_t span;
    int rect;

    if (!gs__inited)
        return GS_E_INIT;
    if (!surface(s) || !r)
        return GS_E_BADARG;
    n = row_bytes(s, r);
    if (!n)
        return GS_E_BADARG;
    if (!gs__held)
        return GS_E_STATE;
    if (!pitch)
        pitch = n;
    rect = (gs__caps.flags & GSC_RECT) != 0;
    if (path_ == GST_DMA) {
        if (!rect)
            return GS_E_UNSUPP;
        if (s->locks)
            return GS_E_STATE;
        return by_dma(s, r, mem, n, pitch, up);
    }
    if (path_ == GST_AUTO && rect && !no_rect && !s->locks) {
        span = (uint32_t)(r->h - 1) * pitch + n;
        if (mem < AP_START && span <= AP_START - mem &&
            (pitch == n ? span >= GST_DMA_MIN : n >= GST_DMA_ROW_MIN)) {
            e = by_dma(s, r, mem, n, pitch, up);
            if (e != GS_E_UNSUPP)
                return e;
            no_rect = 1;        /* a card without RECT_WRITE: the aperture from now on */
        }
    }
    return by_aperture(s, r, mem, n, pitch, up);
}

unsigned gst_upload(gss_surface *s, const struct gs_rect *r, const void *src, unsigned pitch)
{
    return transfer(s, r, (uint32_t)src, pitch, 1);
}

unsigned gst_download(gss_surface *s, const struct gs_rect *r, void *dst, unsigned pitch)
{
    return transfer(s, r, (uint32_t)dst, pitch, 0);
}

/* ---- from a file --------------------------------------------------------------------------------------------- */

/* gst_fload's own checks, before OODOS's. */
static unsigned fload_check(const gss_surface *s, uint32_t offset, uint32_t length)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!surface(s) || offset >= s->bytes || length > s->bytes - offset)
        return GS_E_BADARG;
    if (!gs__held || s->locks)
        return GS_E_STATE;
    return GS_OK;
}

static unsigned fload(gss_surface *s, unsigned file, uint32_t offset, uint32_t length, uint32_t *loaded)
{
    struct gs__vid_fload b;
    unsigned e;

    b.len = sizeof b;
    b.surf = s->handle;
    b.file = (uint16_t)file;
    b.flags = 0;
    b.offset = offset;
    b.length = length;
    e = gs__hw->fload(&b);
    dma_done(s, e);
    if (!e && loaded)
        *loaded = b.length;
    return e;
}

unsigned gst_fload(gss_surface *s, unsigned file, uint32_t offset, uint32_t length, uint32_t *loaded)
{
    unsigned e;

    if (loaded)
        *loaded = 0;
    e = fload_check(s, offset, length);
    return e ? e : fload(s, file, offset, length, loaded);
}

unsigned gst_fload_path(gss_surface *s, const char *path, uint32_t at, uint32_t offset, uint32_t length,
                        uint32_t *loaded)
{
    struct gs__fs_open o;
    struct gs__fs_seek k;
    unsigned e, fh;

    if (loaded)
        *loaded = 0;
    e = fload_check(s, offset, length);
    if (e)
        return e;
    if (!path)
        return GS_E_BADARG;
    o.len = sizeof o;
    o.mode = GS__FSO_READ;
    o.path = path;
    e = oodos_callp(GS__FS_OPEN, &o);
    if (e)
        return e;
    fh = oodos_a;
    if (at) {
        k.len = sizeof k;
        k.handle = (uint16_t)fh;
        k.offset = at;
        k.whence = 0;
        e = oodos_callp(GS__FS_SEEK, &k);
    }
    if (!e)
        e = fload(s, fh, offset, length, loaded);
    oodos_call(GS__FS_CLOSE, fh);
    return e;
}
