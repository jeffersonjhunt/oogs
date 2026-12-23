/* gss.c: OOGS's surfaces: made and freed by OODOS's VID_ALLOC and VID_FREE, locked into the aperture by VID_MAP,
 * with the aperture's room kept by unmapping the surfaces not locked, the least recently locked first.
 *
 * Each first lock maps the surface afresh (VID_MAP gives the address of one already mapped at no more cost than a
 * call), so a surface the card took back meanwhile (a draw command that named it) is never reached at an old
 * address. GSS_MAPPED is GS's belief that the surface holds aperture room: what it may unmap to make room.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

#define NSURF 32u               /* OODOS makes 32 at most, every program's together */

static gss_surface tab[NSURF];
static uint32_t stamp[NSURF];   /* when each was last locked: the least recent is unmapped first */
static uint32_t clock_;
static uint16_t gen[NSURF];     /* each record's generation: one more each time it is cleared */

static int slot(const gss_surface *s)
{
    unsigned i;

    for (i = 0; i < NSURF; ++i)
        if (s == &tab[i])
            return tab[i].handle ? (int)i : -1;
    return -1;
}

unsigned gs__surf_alloc(unsigned w, unsigned h, unsigned format, unsigned flags, gss_surface **out)
{
    struct gs__vid_surface b;
    unsigned i, e, handle;
    gss_surface *s;

    if (!gs__inited)
        return GS_E_INIT;
    if (!gs__held)
        return GS_E_STATE;
    for (i = 0; i < NSURF && tab[i].handle; ++i)
        ;
    if (i == NSURF)
        return GS_E_FULL;
    b.width = (uint16_t)w;
    b.height = (uint16_t)h;
    b.format = (uint16_t)format;
    b.flags = (uint16_t)(flags & (GSS_CLEAR | GSS_MAPPABLE | GSS_BANK));
    e = gs__hw->alloc(&b, &handle);
    if (e)
        return e;
    s = &tab[i];
    s->handle = (uint16_t)handle;
    s->width = (uint16_t)w;
    s->height = (uint16_t)h;
    s->format = (uint16_t)format;
    s->pitch = b.pitch;
    s->bytes = b.bytes;
    s->flags = (uint16_t)(flags & (GSS_CLEAR | GSS_MAPPABLE | GSS_BANK | GSS_FRAME));
    s->locks = 0;
    s->addr = 0;
    stamp[i] = 0;
    if (out)
        *out = s;
    return GS_OK;
}

unsigned gss_alloc(unsigned width, unsigned height, unsigned format, unsigned flags, gss_surface **out)
{
    if (flags & ~(GSS_CLEAR | GSS_MAPPABLE | GSS_BANK))
        return GS_E_BADARG;
    return gs__surf_alloc(width, height, format, flags, out);
}

/* The record cleared, the surface freed first when `card` (else OODOS frees it at the program's end); the freed hook
 * told before, while the record is whole. */
static unsigned free_one(gss_surface *s, unsigned card)
{
    unsigned e = GS_OK;

    if (gs__hooks.freed)
        gs__hooks.freed(s);
    if (card)
        e = gs__hw->free(s->handle);
    s->handle = 0;
    s->flags = 0;
    s->locks = 0;
    s->addr = 0;
    ++gen[s - tab];
    return e;
}

uint16_t gs__surf_gen(const gss_surface *s)
{
    unsigned i;

    for (i = 0; i < NSURF; ++i)
        if (s == &tab[i])
            return tab[i].handle ? gen[i] : GS__NO_GEN;
    return GS__NO_GEN;
}

gss_surface *gs__surf_find(unsigned handle)
{
    unsigned i;

    for (i = 0; i < NSURF; ++i)
        if (tab[i].handle && tab[i].handle == handle)
            return &tab[i];
    return 0;
}

unsigned gss_free(gss_surface *s)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (slot(s) < 0)
        return GS_E_BADARG;
    if ((s->flags & GSS_FRAME) || !gs__held)
        return GS_E_STATE;
    return free_one(s, 1);
}

void gs__surf_free_frames(void)
{
    unsigned i;

    for (i = 0; i < NSURF; ++i)
        if (tab[i].handle && (tab[i].flags & GSS_FRAME))
            free_one(&tab[i], 1);
}

/* Every surface freed. OODOS frees a surface only for the program holding the display: without it (after
 * gsd_close), GS takes it back for the moment, in the mode shown, and gives it back after. If another program holds
 * it, GS forgets the surfaces, and OODOS frees them at the program's end. */
void gs__surf_free_all(void)
{
    unsigned i, card = gs__held, opened = 0;

    for (i = 0; i < NSURF && !tab[i].handle; ++i)
        ;
    if (i == NSURF)
        return;
    if (!card && !gs__hw->open(GS__VSM_CURRENT))
        card = opened = 1;
    for (i = 0; i < NSURF; ++i)
        if (tab[i].handle)
            free_one(&tab[i], card);
    if (opened)
        gs__hw->close();
}

void gs__surf_unmapped_all(void)
{
    unsigned i;

    for (i = 0; i < NSURF; ++i) {
        tab[i].flags &= (uint16_t)~GSS_MAPPED;
        tab[i].locks = 0;
        tab[i].addr = 0;
    }
}

void gs__surf_unmap(gss_surface *s)
{
    gs__hw->unmap(s->handle);   /* (E_BADARG if the card took it back already: unmapped either way) */
    s->flags &= (uint16_t)~GSS_MAPPED;
}

/* The mapped surface not locked that was locked least recently, other than `not`; 0 if none. */
static gss_surface *oldest(const gss_surface *not)
{
    gss_surface *best = 0;
    uint32_t when = 0;
    unsigned i;

    for (i = 0; i < NSURF; ++i)
        if (tab[i].handle && (tab[i].flags & GSS_MAPPED) && !tab[i].locks && &tab[i] != not &&
            (!best || stamp[i] < when)) {
            best = &tab[i];
            when = stamp[i];
        }
    return best;
}

unsigned gss_lock(gss_surface *s, void **addr)
{
    int i = slot(s);
    uint32_t a;
    unsigned e;
    gss_surface *o;

    if (!gs__inited)
        return GS_E_INIT;
    if (i < 0)
        return GS_E_BADARG;
    if (!gs__held)
        return GS_E_STATE;
    if (!s->locks) {
        while ((e = gs__hw->map(s->handle, &a)) == GS_E_APERTURE && (o = oldest(s)) != 0)
            gs__surf_unmap(o);
        if (e)
            return e;
        s->addr = (void *)a;
        s->flags |= GSS_MAPPED;
    }
    ++s->locks;
    stamp[i] = ++clock_;
    if (addr)
        *addr = s->addr;
    return GS_OK;
}

unsigned gss_unlock(gss_surface *s)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (slot(s) < 0)
        return GS_E_BADARG;
    if (!s->locks)
        return GS_E_STATE;
    if (!--s->locks)
        s->addr = 0;
    return GS_OK;
}

uint32_t gss_addr(const gss_surface *s, unsigned x, unsigned y)
{
    uint32_t a;

    if (!s->locks)
        return 0;
    switch (s->format) {
    case GS_I1:
        x >>= 3;
        break;
    case GS_I4:
        x >>= 1;
        break;
    case GS_RGB444:
        x <<= 1;
        break;
    }
    a = (uint32_t)s->addr;
    return a + (uint32_t)y * s->pitch + x;
}

unsigned gss_unmap_all(void)
{
    unsigned i;

    if (!gs__inited)
        return GS_E_INIT;
    for (i = 0; i < NSURF; ++i)
        if (tab[i].handle && (tab[i].flags & GSS_MAPPED) && !tab[i].locks)
            gs__surf_unmap(&tab[i]);
    return GS_OK;
}
