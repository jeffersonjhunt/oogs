/* gst.c: OOGS's transfers: a rectangle between the program's memory and a surface, through the aperture, a row at a
 * time by gst_copy (copy.s). G3 adds the DMA path (OODOS's VID_WRITE and VID_READ) for large ones.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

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

static unsigned transfer(gss_surface *s, const struct gs_rect *r, uint32_t mem, unsigned pitch, int up)
{
    unsigned n, row, e;
    uint32_t card;

    if (!gs__inited)
        return GS_E_INIT;
    if (!s || !s->handle || !r)
        return GS_E_BADARG;
    n = row_bytes(s, r);
    if (!n)
        return GS_E_BADARG;
    if (!pitch)
        pitch = n;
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

unsigned gst_upload(gss_surface *s, const struct gs_rect *r, const void *src, unsigned pitch)
{
    return transfer(s, r, (uint32_t)src, pitch, 1);
}

unsigned gst_download(gss_surface *s, const struct gs_rect *r, void *dst, unsigned pitch)
{
    return transfer(s, r, (uint32_t)dst, pitch, 0);
}
