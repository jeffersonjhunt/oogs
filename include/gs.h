/* gs.h: OOGS, One Off Graphics & Sound ("GS"), the OO-2's library for games and multimedia programs.
 *
 * The core, prefix gs_: the version, the caps, the errors, gs_init and gs_shutdown. A program includes this file
 * alone: it brings the modules' headers (gs/gsd.h display, gs/gss.h surfaces, gs/gst.h transfers and file loads,
 * gs/gsi.h input and timing, gs/gsl.h draw lists, gs/gsp.h sprites, tiles and fonts, gs/gsn.h sound, gs/gsr.h scaled
 * columns, gs/gsj.h jobs on the CPUs, gs/gsa.h the OO-AP's jobs) after it. docs/reference.md, docs/drawing.md,
 * docs/transfers.md, docs/sound.md, docs/rendering.md and docs/jobs.md are the reference for every call.
 *
 * The rules every call keeps:
 *
 * - OOCC's calling convention (oocc's spec/abi-65816.md, the LARGE model, `cl65 -t oodos`). C and ca65 both call GS.
 * - A call returns 0, or an error: OODOS's own (GS_E_ below, numbered as OODOS numbers them) passed through as it
 *   came, or one of GS's (GS_E_VERSION and on, from $80). A call that returns something else says so.
 * - A record GS fills or reads starts with its length, so it only grows: a program sets `len` to the size it was
 *   built with, and GS fills or reads that much and no more.
 * - What a program may use is what these headers publish: the calls and the records. Anything named gs__ is
 *   private.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_H
#define GS_H

#include <stdint.h>

/* GS's version: its major in the high byte, its minor in the low. A program passes the version it was built with
 * to gs_init; caps.version is the version linked. */
#define GS_VERSION_MAJOR 0u
#define GS_VERSION_MINOR 1u
#define GS_VERSION ((GS_VERSION_MAJOR << 8) | GS_VERSION_MINOR)

/* ---- errors ----------------------------------------------------------------------------------------------------
 * OODOS's, passed through as they came (the OODOS 2.x Programmer's Guide, chapter 1): */
#define GS_OK          0x0000u
#define GS_E_BADARG    0x0002u /* an argument out of range */
#define GS_E_NOMEM     0x0003u /* card memory, or the program's */
#define GS_E_NOTFOUND  0x0004u /* no such thing; or no one holds the display or the input device */
#define GS_E_FULL      0x0005u /* 32 surfaces, every program's together; 256 sound objects, the program's */
#define GS_E_BUSY      0x0006u /* another program holds the display or the input device; the sound card busy */
#define GS_E_IO        0x0009u /* the card didn't answer */
#define GS_E_UNSUPP    0x0017u /* the card can't do that */
#define GS_E_NODEV     0x0018u /* no such card */
#define GS_E_APERTURE  0x0019u /* no room in the aperture, even with every unlocked surface unmapped */
#define GS_E_NOFUNC    0x0001u /* OODOS has no such call: no font manager before OODOS 2.9 */
#define GS_E_BADNAME   0x0011u /* a font's name over 55 characters */
#define GS_E_BADFONT   0x001Au /* not a font OODOS loads */
#define GS_E_NOJOB     0x001Bu /* (OODOS 2.18) the OO-AP's: a poll with no job to poll (gs/gsa.h) */
#define GS_E_ISDIR     0x0010u /* a folder's handle or path where a file is needed: gst_fload, gst_fload_path,
                               * gsn_sample_fload, gsn_music_fload, gsn_stream_ffeed */
/* gst_fload_path passes FS_OPEN's errors through too: GS_E_NOTFOUND (no such file), and the file group's others
 * (the OODOS 2.x Programmer's Guide, chapter 5). */
/* GS's own: */
#define GS_E_VERSION   0x0080u /* gs_init: built for a GS this one isn't (another major, a later minor) */
#define GS_E_INIT      0x0081u /* gs_init not called, or called twice */
#define GS_E_STATE     0x0082u /* not now: no display held, no buffers, a surface not locked, input not open */
#define GS_E_NOMODE    0x0083u /* gsd_mode: the card lists no screen mode of that size */
#define GS_E_FORMAT    0x0084u /* gsd_buffers: no layer shows a frame of that size and format on this card */
#define GS_E_HELD      0x0085u /* gsn_open: another program holds the sound card (one program at a time) */

/* ---- surface formats (the card's) ------------------------------------------------------------------------------- */
#define GS_I1      1u /* 1 bit a pixel, a palette index; the leftmost pixel in bit 7 */
#define GS_I4      2u /* 4 bits, the left pixel in the high half */
#define GS_I8      3u /* a byte, a palette index */
#define GS_RGB444  4u /* a word, $0RGB, no palette (bit 15 transparent) */

/* A rectangle, in pixels. */
struct gs_rect {
    uint16_t x, y, w, h;
};

/* ---- the caps ---------------------------------------------------------------------------------------------------
 * What the machine has, read once by gs_init. Versioned by its length: a program sets len to sizeof(struct gs_caps)
 * as it was built, and gs_init fills that much (a later GS adds fields at the end, never otherwise). */
struct gs_caps {
    uint16_t len;          /* in: the room; out: the bytes filled */
    uint16_t version;      /* GS's version, linked: GS_VERSION's form */
    uint16_t os_version;   /* OODOS's: major in the high byte, minor in the low ($020E is 2.14) */
    uint16_t flags;        /* GSC_ below: what there is */
    uint16_t vid_iface;    /* OODOS's video group's interface version (0: none) */
    uint16_t in_iface;     /* its input group's */
    uint16_t tm_iface;     /* its timing group's */
    uint16_t vid_fw;       /* the video card's firmware: major in the high byte, minor in the low */
    uint16_t vid_features; /* its feature bytes: DP_FEATURES byte 0 (the protocol's) low, byte 2 (video's) high */
    uint16_t vid_mem;      /* its memory, in 64 KB units */
    uint32_t vid_free;     /* its memory free at gs_init, in bytes */
    uint32_t ap_base;      /* the aperture's address ($F00000) */
    uint32_t ap_size;      /* its bytes */
    uint16_t modes;        /* the screen modes the card lists, 1 at least */
    /* G4's, the sound card (OODOS's SND_INFO): */
    uint16_t snd_iface;    /* OODOS's sound group's interface version (0: none) */
    uint16_t snd_fw;       /* the sound card's firmware: major in the high byte, minor in the low */
    uint16_t snd_features; /* its FEATURES byte (DP_FEATURES byte 2) low, FEATURES2 (byte 3) high: gs/gsn.h's GSN_FT_ */
    uint16_t snd_mem;      /* its store, in 64 KB units */
    uint32_t snd_free;     /* its store's bytes free at gs_init */
    /* G5's: */
    uint16_t flags2;       /* GSC2_ below: more of what there is */
    uint16_t vid_features2; /* the video card's DP_FEATURES byte 3 (the video class's second) low, byte 4 high */
    uint16_t ap_fw;        /* the OO-AP's firmware: major in the high byte, minor in the low (0: none) */
    uint16_t ap_features;  /* its DP_FEATURES: byte 0 (the protocol's) low, byte 2 (the card's) high */
};

/* caps.flags */
#define GSC_VIDEO    0x0001u /* a video card is up */
#define GSC_DRAW     0x0002u /* its draw commands and VSYNC (DP_FEATURES byte 2 bit 0) */
#define GSC_MODES    0x0004u /* its list of screen modes (byte 2 bit 3) */
#define GSC_CURSOR   0x0008u /* its text cursor (byte 2 bit 4) */
#define GSC_POINTER  0x0010u /* its mouse pointer (byte 2 bit 5) */
#define GSC_WIDE256  0x0020u /* bitmap 256's WIDE: 320 across (byte 2 bit 6) */
#define GSC_BANK     0x0040u /* surfaces held at a 64 KB bank's start of the aperture (byte 2 bit 7) */
#define GSC_RECT     0x0080u /* OODOS moves rectangles by DMA (VID_WRITE, VID_READ: video interface 6, OODOS
                              * 2.14): gst_upload and gst_download use them (gs/gst.h) */
#define GSC_INPUT    0x0100u /* OODOS's input group: the USB card's keyboard and mouse can be opened */
#define GSC_INWAIT   0x0200u /* IN_WAIT (input interface 4) */
#define GSC_OOAP     0x0400u /* an OO-AP is fitted (OODOS 2.14's AP_INFO) */
#define GSC_VBLANK   0x0800u /* vertical blank as an event (OODOS's O3, oodos issue 199): not yet; 0 */
#define GSC_SOUND    0x1000u /* a sound card is up, and OODOS's sound group: gsn_open can take it */

/* caps.flags2 (G5) */
#define GSC2_SCOL    0x0001u /* the video card's scaled-column command (V4, oo-2 issue 42), and OODOS's VID_DRAW
                              * takes it: gsr_cols on the card. Not yet in any card or OODOS: 0 */
#define GSC2_APJOB   0x0002u /* an OO-AP OODOS drives, and OODOS gives programs its jobs and overlays (group $15's
                              * interface 2, OODOS 2.18): gsa_open can take it (gs/gsa.h) */

/* Start GS: the first call. `version` is GS_VERSION as the program was built; `caps` (may be 0) is filled as its
 * len asks. Reads OODOS's versions and the cards; takes nothing (the display is gsd_mode's, the input gsi_open's,
 * the sound card gsn_open's).
 * Errors: GS_E_VERSION, GS_E_INIT (called twice), GS_E_BADARG (caps->len under 2), GS_E_UNSUPP (a video card,
 * and an OODOS before 2.12, whose video group, before interface 4, has no list of modes): GS isn't started. */
unsigned gs_init(unsigned version, struct gs_caps *caps);

/* GS's own copy of the caps, filled at gs_init (0 before it). */
const struct gs_caps *gs_caps(void);

/* End GS: gives back what it holds (the OO-AP if gsa_open took it, the sound card, the input device, the display, every
 * surface GS made), so the program leaves nothing behind. OODOS would do the same at the program's end however it
 * ended; gs_shutdown is for a program that goes on without GS. Surfaces left after gsd_close are freed too: GS takes
 * the display back for the moment, in the mode shown, to free them (OODOS frees a surface only for the program holding
 * the display); if another program holds it then, OODOS frees them at the program's end. gs_init may be called again
 * after it. */
unsigned gs_shutdown(void);

#include "gs/gss.h"
#include "gs/gsd.h"
#include "gs/gst.h"
#include "gs/gsi.h"
#include "gs/gsf.h"             /* (oogs#37) 16.16 fixed point, gsf_: complete alone, like gs/gsj.h */
#include "gs/gsl.h"
#include "gs/gsp.h"
#include "gs/gsn.h"
#include "gs/gsr.h"
#include "gs/gsj.h"
#include "gs/gsa.h"

#endif
