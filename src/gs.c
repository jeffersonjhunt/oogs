/* gs.c: OOGS's core: gs_init and the caps, gs_shutdown, and the hardware layer's table over OODOS's video calls.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

uint8_t gs__inited;
uint8_t gs__rpath;
struct gs_caps gs__caps;
struct gs__hooks gs__hooks;     /* (all 0: G2 sets its own) */

/* ---- the hardware layer: OODOS's calls ---------------------------------------------------------------------- */

static unsigned hw_open(unsigned mode) { return oodos_call(GS__VID_OPEN, mode); }
static unsigned hw_close(void) { return oodos_call(GS__VID_CLOSE, 0); }
static unsigned hw_screen(unsigned mode) { return oodos_call(GS__VID_SCREEN, mode); }
static unsigned hw_free(unsigned h) { return oodos_call(GS__VID_FREE, h); }
static unsigned hw_unmap(unsigned h) { return oodos_call(GS__VID_UNMAP, h); }
static unsigned hw_palset(const struct gs__vid_range *b) { return oodos_callp(GS__VID_PALSET, b); }
static unsigned hw_palget(const struct gs__vid_range *b) { return oodos_callp(GS__VID_PALGET, b); }
static unsigned hw_layer(const struct gs__vid_layer *b) { return oodos_callp(GS__VID_LAYER, b); }
static unsigned hw_display(const struct gs__vid_display *b) { return oodos_callp(GS__VID_DISPLAY, b); }

static unsigned hw_alloc(struct gs__vid_surface *b, unsigned *handle)
{
    unsigned e;

    b->len = sizeof *b;
    e = oodos_callp(GS__VID_ALLOC, b);
    if (!e)
        *handle = oodos_a;
    return e;
}

static unsigned hw_map(unsigned h, uint32_t *addr)
{
    unsigned e = oodos_call(GS__VID_MAP, h);

    if (!e)
        *addr = (uint32_t)oodos_x << 16 | oodos_a;
    return e;
}

/* The card's VSYNC: back at the start of the next vertical blank. */
static unsigned hw_vsync(void)
{
    static const struct {
        uint16_t len, op, arglen;
        const void *args;
    } b = { 10, GS__VOP_VSYNC, 0, 0 };

    return oodos_callp(GS__VID_DRAW, &b);
}

/* One draw command: back once the card has drawn it. */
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

static unsigned hw_font_close(unsigned font) { return oodos_call(GS__FNT_CLOSE, font); }
static unsigned hw_write(const struct gs__vid_rect *b) { return oodos_callp(GS__VID_WRITE, b); }
static unsigned hw_read(const struct gs__vid_rect *b) { return oodos_callp(GS__VID_READ, b); }
static unsigned hw_fload(struct gs__vid_fload *b) { return oodos_callp(GS__VID_FLOAD, b); }

/* (G4) The sound card, by OODOS's sound group. */
static unsigned hw_snd_open(void) { return oodos_call(GS__SND_OPEN, 0); }
static unsigned hw_snd_close(void) { return oodos_call(GS__SND_CLOSE, 0); }
static unsigned hw_snd_free(unsigned obj) { return oodos_call(GS__SND_FREE, obj); }

/* SND_LOAD, or with `file` (a handle, 1 up) SND_FLOAD: the block's from, length and result filled by the caller
 * but for SND_FLOAD's file. *obj (may be 0) the new object (A). */
static unsigned hw_snd_load(struct gs__snd_load *b, unsigned file, unsigned *obj)
{
    unsigned e;

    b->len = sizeof *b;
    if (file) {
        b->from.f.file = (uint16_t)file;
        b->from.f.zero = 0;
    }
    e = oodos_callp(file ? GS__SND_FLOAD : GS__SND_LOAD, b);
    if (!e && obj)
        *obj = oodos_a;
    return e;
}

static unsigned hw_snd_cmd(unsigned op, const void *args, unsigned arglen, void *res, unsigned *reslen,
                           unsigned *a)
{
    struct {
        uint16_t len, op, arglen;
        const void *args;
        void *res;
        uint16_t reslen;
    } b;
    unsigned e;

    b.len = 16;
    b.op = (uint16_t)op;
    b.arglen = (uint16_t)arglen;
    b.args = args;
    b.res = res;
    b.reslen = (uint16_t)(res && reslen ? *reslen : 0);
    e = oodos_callp(GS__SND_CMD, &b);
    if (!e) {
        if (a)
            *a = oodos_a;
        if (reslen)
            *reslen = b.reslen;
    }
    return e;
}

/* No batched draw call on today's OODOS (O2): batch and sync 0, a list sent a command at a time. */
static const struct gs__hw hw_oodos = {
    hw_open, hw_close, hw_screen, hw_alloc, hw_free, hw_map, hw_unmap,
    hw_palset, hw_palget, hw_layer, hw_display, hw_vsync,
    hw_draw, 0, 0, hw_sprites, hw_font_open, hw_font_close,
    hw_write, hw_read, hw_fload,
    hw_snd_open, hw_snd_close, hw_snd_load, hw_snd_free, hw_snd_cmd
};
const struct gs__hw *gs__hw = &hw_oodos;

/* ---- the caps -------------------------------------------------------------------------------------------------- */

struct os_version {             /* OS_VERSION, as far as group $15 */
    uint16_t len;
    uint8_t major, minor;
    uint16_t build;
    uint8_t flags, patch, rommaj, rommin;
    uint16_t recver, ngroups;
    uint16_t groups[0x16];
};

struct cards {                  /* OS_CARDS, two bytes an entry: the module and the ID */
    uint16_t len;
    uint8_t count, esize;
    uint8_t entry[15][2];
};

struct ap_info {                /* AP_INFO, as far as its features */
    uint16_t len, flags, owner;
    uint8_t id, status;
    uint16_t fwver, fwbuild;    /* (fwver: the major first) */
    uint8_t features[8];
};

struct card_entry {             /* an OS_CARDS entry, as far as its features */
    uint8_t module, id, flags, cls, board, proto, fwmaj, fwmin;
    uint16_t fwbuild, mem;
    uint8_t hwrev, pad[3];
    uint8_t features[8];
};

struct card_list {              /* OS_CARDS, whole entries to their features: the video card's byte 3 and 4 */
    uint16_t len;
    uint8_t count, esize;
    struct card_entry entry[15];
};
#define GS__CDF_DP    0x01u
#define GS__CLASS_VID 1u

static uint16_t group(const struct os_version *v, unsigned g)
{
    return g < v->ngroups && 14u + 2u * g < v->len ? v->groups[g] : 0;
}

static void read_caps(struct gs_caps *c)
{
    static struct os_version v;
    static struct cards cd;
    static struct card_list cl;
    struct gs__vid_info vi;
    struct gs__vid_mode m;
    struct gs__snd_info si;
    struct ap_info ap;
    unsigned i, f;

    c->len = sizeof *c;
    c->version = GS_VERSION;

    v.len = sizeof v;
    if (!oodos_callp(GS__OS_VERSION, &v)) {
        c->os_version = oodos_a;
        c->vid_iface = group(&v, 0x10);
        c->in_iface = group(&v, 0x12);
        c->tm_iface = group(&v, 0x13);
        c->snd_iface = group(&v, 0x11);
    }

    vi.len = sizeof vi;
    if (!oodos_callp(GS__VID_INFO, &vi) && vi.len >= sizeof vi && (vi.flags & GS__VIF_CARD)) {
        c->flags |= GSC_VIDEO;
        c->vid_fw = (uint16_t)(vi.fwver << 8 | vi.fwver >> 8); /* (the block has the major first) */
        c->vid_features = vi.features;
        c->vid_mem = vi.memsize;
        c->vid_free = vi.free;
        c->ap_base = vi.aperture;
        c->ap_size = vi.apsize;
        f = vi.features >> 8;   /* DP_FEATURES's byte 2, the video class's */
        if (f & 0x01)
            c->flags |= GSC_DRAW;
        if (f & 0x08)
            c->flags |= GSC_MODES;
        if (f & 0x10)
            c->flags |= GSC_CURSOR;
        if (f & 0x20)
            c->flags |= GSC_POINTER;
        if (f & 0x40)
            c->flags |= GSC_WIDE256;
        if (f & 0x80)
            c->flags |= GSC_BANK;
        if (c->vid_iface >= 6)
            c->flags |= GSC_RECT;
        m.len = sizeof m;
        m.index = GS__VSM_CURRENT;
        c->modes = oodos_callp(GS__VID_MODE, &m) ? 1 : m.count;
        /* (G5) DP_FEATURES bytes 3 and 4, past VID_INFO's two: OS_CARDS's entry for the video card (OODOS 2.10) */
        cl.len = sizeof cl;
        cl.esize = sizeof cl.entry[0];
        if (!oodos_callp(GS__OS_CARDS, &cl) && cl.esize == sizeof cl.entry[0])
            for (i = 0; i < cl.count && i < 15; ++i)
                if (cl.entry[i].cls == GS__CLASS_VID && (cl.entry[i].flags & GS__CDF_DP))
                    c->vid_features2 = (uint16_t)(cl.entry[i].features[3] | (unsigned)cl.entry[i].features[4] << 8);
    }

    /* The USB card at a revision OODOS drives ($B2 on): OS_CARDS (OODOS 2.10). Before it, the input group's being
     * there says no more than that, so it is taken as the card's. */
    if (c->in_iface) {
        cd.len = sizeof cd;
        cd.esize = 2;
        if (oodos_callp(GS__OS_CARDS, &cd)) {
            c->flags |= GSC_INPUT;
        } else {
            for (i = 0; i < cd.count && i < 15; ++i)
                if ((cd.entry[i][1] & 0xF0) == 0xB0 && (cd.entry[i][1] & 0x0F) >= 2)
                    c->flags |= GSC_INPUT;
        }
        if (c->in_iface >= 4)
            c->flags |= GSC_INWAIT;
    }

    /* (G4) The sound card: SND_INFO, which any program may ask. */
    if (c->snd_iface) {
        si.len = sizeof si;
        if (!oodos_callp(GS__SND_INFO, &si) && si.len >= 24 && (si.flags & GS__SNF_CARD)) {
            c->flags |= GSC_SOUND;
            c->snd_fw = (uint16_t)(si.fwver << 8 | si.fwver >> 8);    /* (the block has the major first) */
            c->snd_features = (uint16_t)(si.features | (unsigned)si.features2 << 8);
            c->snd_mem = si.memsize;
            c->snd_free = si.free;
        }
    }

    ap.len = sizeof ap;
    if (!oodos_callp(GS__AP_INFO, &ap) && ap.len >= 4 && (ap.flags & 1))
        c->flags |= GSC_OOAP;
    if (ap.len >= sizeof ap && (ap.flags & 1)) {    /* (G5) an OO-AP OODOS drives: its firmware and features */
        c->ap_fw = (uint16_t)(ap.fwver << 8 | ap.fwver >> 8);
        c->ap_features = (uint16_t)(ap.features[0] | (unsigned)ap.features[2] << 8);
    }
    /* (G5d) GSC2_APJOB: OODOS 2.18's group $15 interface 2 (the OO-AP's jobs), and a card it drives. GSC2_SCOL waits
     * for the card's scaled-column command, which no card has yet: 0. */
    if ((c->flags & GSC_OOAP) && group(&v, 0x15) >= 2)
        c->flags2 |= GSC2_APJOB;
}

/* ---- the calls ----------------------------------------------------------------------------------------------- */

unsigned gs_init(unsigned version, struct gs_caps *caps)
{
    const uint8_t *from;
    uint8_t *to;
    unsigned n, i;

    if (gs__inited)
        return GS_E_INIT;
    if ((version >> 8) != GS_VERSION_MAJOR || (version & 0xFF) > GS_VERSION_MINOR)
        return GS_E_VERSION;
    if (caps && caps->len < 2)
        return GS_E_BADARG;

    to = (uint8_t *)&gs__caps;
    for (i = 0; i < sizeof gs__caps; ++i)
        to[i] = 0;
    read_caps(&gs__caps);
    /* GS chooses the screen by the card's list of modes (VID_MODE, and VID_OPEN's mode): the video group's
     * interface 4, OODOS 2.12. */
    if ((gs__caps.flags & GSC_VIDEO) && gs__caps.vid_iface < 4)
        return GS_E_UNSUPP;
    gs__time_reset();
    gs__display_reset();
    gs__xfer_reset();
    gs__rpath = 0;              /* GSR_AUTO */
    gs__inited = 1;

    if (caps) {
        n = caps->len < sizeof gs__caps ? caps->len : sizeof gs__caps;
        from = (const uint8_t *)&gs__caps;
        to = (uint8_t *)caps;
        for (i = 2; i < n; ++i)
            to[i] = from[i];
        caps->len = n;
    }
    return GS_OK;
}

const struct gs_caps *gs_caps(void)
{
    return gs__inited ? &gs__caps : 0;
}

unsigned gs_shutdown(void)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (gs__hooks.ap_shutdown)   /* (G5d) the OO-AP, its batch out waited for */
        gs__hooks.ap_shutdown();
    if (gs__hooks.snd_shutdown)  /* (G4) the sound card first: its events come by the input device */
        gs__hooks.snd_shutdown();
    if (gs__hooks.rnd_shutdown)  /* (G5) the scalers' memory, and the textures */
        gs__hooks.rnd_shutdown();
    gsi_close();
    if (gs__held)
        gs__frames_drop();
    gs__surf_free_all();        /* (while the display is held: OODOS frees a surface only then) */
    if (gs__hooks.shutdown)
        gs__hooks.shutdown();
    if (gs__held)
        gsd_close();
    gs__inited = 0;
    return GS_OK;
}
