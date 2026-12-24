/* gs/gst.h: OOGS's transfers, prefix gst_. Included by gs.h.
 *
 * Bulk data onto the video card, two ways, both by DMA where OODOS has it (docs/transfers.md, "How data moves on the
 * OO-2", says which to use when, with the times measured):
 *
 * - **From memory:** a rectangle moved between the program's memory and a surface, gst_upload and gst_download. On an
 *   OODOS whose video interface is 6 or later (2.14, caps GSC_RECT) a large one goes by DMA, OODOS's VID_WRITE and
 *   VID_READ, the CPU copying nothing; a small one, and every one on an older OODOS, goes through the aperture, the
 *   CPU storing each byte (a copy in assembly, a row at a time). The same call chooses (gst_path).
 * - **From a file:** a surface's bytes, or a run of them at an offset, loaded straight from a file, gst_fload and
 *   gst_fload_path, by OODOS's VID_FLOAD: OODOS reads the file and moves it to the card by DMA, a piece at a time, so
 *   the program needs no memory for it, and a surface larger than its free memory loads all the same.
 *
 * (A file read into the program's own memory by OODOS's FS_READ is DMA too: from the SD card to OODOS's sector cache
 * and from there to the program's memory, the CPU copying no whole sector. C's fread() adds a copy by the CPU from its
 * stream's buffer. docs/transfers.md says which to use when.)
 *
 * In memory a rectangle's rows are `pitch` bytes apart (0: packed, each row its width in the surface's format, as
 * VID_WRITE takes them). The memory may be anywhere the program's own, and may cross banks.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GST_H
#define GS_GST_H

#include <stdint.h>

/* ---- from memory ----------------------------------------------------------------------------------------------- */

/* `r` of surface `s` written from `src`. The rectangle must lie inside the surface and, on I1 and I4, start and end
 * on whole bytes (x and w multiples of 8 on I1, of 2 on I4). Needs the display held (gsd_mode).
 *
 * The path (gst_path): by DMA when OODOS has VID_WRITE (caps GSC_RECT), the rectangle is large (packed rows:
 * GST_DMA_MIN bytes or more in all; rows `pitch` apart, not packed: each row GST_DMA_ROW_MIN bytes or more, one
 * VID_WRITE a row then), the surface isn't locked (a DMA
 * transfer takes a surface out of the aperture, which would end the program's address), and the memory is below the
 * aperture (below $F00000). Else through the aperture: the surface locked for the copy and unlocked after (a lock
 * the program holds stays). A surface moved by DMA, or one a DMA transfer failed on, is out of the aperture after
 * (GSS_MAPPED clear): its next gss_lock maps it again.
 *
 * Errors: GS_E_INIT, GS_E_BADARG (the rectangle, or `s`), GS_E_STATE (no display held; GST_DMA on a locked surface),
 * GS_E_UNSUPP (GST_DMA without GSC_RECT), gss_lock's, OODOS's VID_WRITE's (GS_E_BADARG: memory not the program's;
 * GS_E_IO). */
unsigned gst_upload(gss_surface *s, const struct gs_rect *r, const void *src, unsigned pitch);

/* `r` of surface `s` read into `dst`, as gst_upload takes it (by VID_READ on the DMA path). */
unsigned gst_download(gss_surface *s, const struct gs_rect *r, void *dst, unsigned pitch);

/* The rectangles' path, for every gst_upload and gst_download after it, until gs_shutdown (gs_init starts at
 * GST_AUTO). GST_APERTURE is G1's path, a program's choice where it measures one against the other; GST_DMA is DMA
 * or an error, never the aperture. Errors: GS_E_INIT, GS_E_BADARG (another value). */
#define GST_AUTO      0u    /* DMA where it can and the rectangle is large, else the aperture (gst_upload) */
#define GST_APERTURE  1u    /* the aperture always */
#define GST_DMA       2u    /* DMA always: GS_E_UNSUPP without caps GSC_RECT, GS_E_STATE on a locked surface */
unsigned gst_path(unsigned path);

/* GST_AUTO's sizes at which DMA takes over from the aperture, in bytes: below them, OODOS's calls and the DMA's
 * start cost more than the CPU's stores (docs/transfers.md has the times). GST_DMA_MIN is a packed rectangle's
 * bytes in all (one VID_WRITE); GST_DMA_ROW_MIN a row's, for rows not packed (one VID_WRITE a row, against one lock
 * for the whole rectangle by the aperture). Chosen from the measurement, not promised: a later GS may change them. */
#define GST_DMA_MIN      64u
#define GST_DMA_ROW_MIN  384u

/* The copy under the aperture path, for a program's own use: `n` bytes from address `src` to address `dst`, each a
 * 24-bit address as a number, either or both crossing banks. Hand-written assembly (src/copy.s). */
void gst_copy(uint32_t dst, uint32_t src, unsigned n);

/* ---- from a file ----------------------------------------------------------------------------------------------- */

/* Surface `s`'s bytes loaded from `file`, a handle the program has open for reading (OODOS's FS_OPEN), from the file's
 * position: `length` bytes (0: the rest of the file) put at `offset` bytes from the surface's start. *loaded (may be 0)
 * the bytes loaded, and the file's position past them; *loaded is 0 after any error. By OODOS's VID_FLOAD: the bytes go
 * from the file to the card by DMA, through OODOS's own buffer, never the program's memory.
 *
 * **Bytes, not a rectangle.** The file's bytes land in the surface's memory as they are, row after row at the
 * surface's pitch (s->pitch, never padded), in its format: a whole surface is a file of s->bytes, its rows top
 * first. A picture saved so loads with one call; a run of rows loads at offset y * s->pitch. A sheet of pictures
 * (sprites, tiles) loads only if its file is laid out as the surface is, the same width and format; G7's asset
 * format will settle sheets.
 *
 * Needs the display held, and the surface not locked (the load takes it out of the aperture, as a draw command
 * does; GSS_MAPPED is clear after). Errors: GS_E_INIT, GS_E_BADARG (`s`; `offset` and `length` past the surface; or
 * OODOS's: no bytes at the file's position, `length` past the file's end, the rest of the file past the surface),
 * GS_E_STATE (no display; the surface locked), GS_E_NOTFOUND (a handle not open), GS_E_ISDIR, GS_E_IO (a read
 * error part way: some of the bytes, how many unknown, are in the surface, and *loaded is 0). A refusal moves no
 * byte and leaves the file's position. */
unsigned gst_fload(gss_surface *s, unsigned file, uint32_t offset, uint32_t length, uint32_t *loaded);

/* The same from a file by its path: GS opens it for reading, starts at byte `at` of it, loads as gst_fload, and
 * closes it, whatever happened. Errors: gst_fload's, and FS_OPEN's and FS_SEEK's (GS_E_NOTFOUND: no such file). */
unsigned gst_fload_path(gss_surface *s, const char *path, uint32_t at, uint32_t offset, uint32_t length,
                        uint32_t *loaded);

#endif
