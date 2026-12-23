/* gs/gst.h: OOGS's transfers, prefix gst_. Included by gs.h.
 *
 * A rectangle moved between the program's memory and a surface. G1 moves every one through the aperture, the CPU
 * storing each byte (a copy in assembly, a row at a time); from G3 a large one goes by DMA (OODOS's VID_WRITE and
 * VID_READ) and a small one through the aperture, the same call choosing by its size.
 *
 * In memory the rectangle's rows are `pitch` bytes apart (0: packed, each row its width in the surface's format, as
 * VID_WRITE takes them). The memory may be anywhere the program's own, and may cross banks.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GST_H
#define GS_GST_H

#include <stdint.h>

/* `r` of surface `s` written from `src`. The rectangle must lie inside the surface and, on I1 and I4, start and end
 * on whole bytes (x and w multiples of 8 on I1, of 2 on I4). The surface is locked for the copy and unlocked after
 * (a lock the program holds stays). Errors: GS_E_BADARG (the rectangle), gss_lock's. */
unsigned gst_upload(gss_surface *s, const struct gs_rect *r, const void *src, unsigned pitch);

/* `r` of surface `s` read into `dst`, as gst_upload takes it. */
unsigned gst_download(gss_surface *s, const struct gs_rect *r, void *dst, unsigned pitch);

/* The copy under both, for a program's own use: `n` bytes from address `src` to address `dst`, each a 24-bit
 * address as a number, either or both crossing banks. Hand-written assembly (src/copy.s). */
void gst_copy(uint32_t dst, uint32_t src, unsigned n);

#endif
