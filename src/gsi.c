/* gsi.c: OOGS's input and timing. The state area is GS's own, brought up to date at each gsi_poll from the events
 * in OODOS's input queue (IN_READ), which are kept in a ring for gsi_event; the clock is OODOS's TM_MS; the frame
 * counter counts gsd_flip's flips; the pace is a due time for each frame, waited for (TM_SLEEP) before the flip.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

uint32_t gs__frames;

#define INK_KEY    0x01u
#define INK_MOUSE  0x02u
#define INK_DEVICE 0x08u
#define INO_TAKE   0x0100u

#define RING 64u                /* events kept for gsi_event */
#define BATCH 8u                /* events read a call */

static struct gsi_state st;
static uint8_t opened;
static struct gsi_event ring[RING];
static uint8_t head, kept, ring_lost;
static struct gsi_event batch[BATCH];
static uint16_t area_w = 640, area_h = 480;

static uint16_t pace_hz;
static uint8_t pace_started;
static uint32_t pace_due;
static uint16_t pace_acc;

struct in_status {              /* IN_STATUS, 20 bytes */
    uint16_t len, owner, kinds, waiting, lost;
    uint8_t devices, pads, mods, mbuttons, game, flags;
    uint8_t paddles[4];
};

struct in_read {                /* IN_READ, 12 bytes */
    uint16_t len, flags;
    void *buf;
    uint16_t max, done;
};

/* ---- the clock ------------------------------------------------------------------------------------------------- */

uint32_t gsi_ms(void)
{
    oodos_call(GS__TM_MS, 0);
    return (uint32_t)oodos_x << 16 | oodos_a;
}

uint32_t gsi_frame(void)
{
    return gs__frames;
}

unsigned gsi_sleep(unsigned ms)
{
    return oodos_call(GS__TM_SLEEP, ms);
}

unsigned gsi_pace(unsigned hz)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (hz > 1000)
        return GS_E_BADARG;
    pace_hz = (uint16_t)hz;
    pace_started = 0;
    return GS_OK;
}

/* Before a flip: wait for this frame's time. The first frame after gsi_pace is due at once; each after it a frame's
 * time (1000 / hz ms, its remainder carried) after the one before, or, when that time has passed, now. */
void gs__pace_wait(void)
{
    uint32_t now;

    if (!pace_hz)
        return;
    now = gsi_ms();
    if (!pace_started) {
        pace_started = 1;
        pace_due = now;
        pace_acc = 0;
        return;
    }
    pace_due += 1000u / pace_hz;
    pace_acc += 1000u % pace_hz;
    if (pace_acc >= pace_hz) {
        pace_acc -= pace_hz;
        ++pace_due;
    }
    if ((int32_t)(pace_due - now) > 0)
        gsi_sleep((unsigned)(pace_due - now));
    else {
        pace_due = now;         /* late: not caught up */
        pace_acc = 0;
    }
}

void gs__time_reset(void)
{
    gs__frames = 0;
    pace_hz = 0;
    pace_started = 0;
}

/* ---- the input device ------------------------------------------------------------------------------------------ */

static void clear_keys(void)
{
    unsigned i;

    for (i = 0; i < sizeof st.keys; ++i)
        st.keys[i] = 0;
}

/* The modifiers, the buttons and the devices as the USB card has them now. */
static void read_status(void)
{
    struct in_status s;

    s.len = sizeof s;
    if (!oodos_callp(GS__IN_STATUS, &s) && s.len >= 14) {
        st.devices = s.devices;
        st.mods = s.mods;
        st.buttons = s.mbuttons;
    }
}

unsigned gsi_open(unsigned kinds)
{
    unsigned a = INK_DEVICE, e;

    if (!gs__inited)
        return GS_E_INIT;
    if (opened)
        return GS_E_BUSY;
    if (kinds & GSI_KEYS)
        a |= INK_KEY;
    if (kinds & GSI_MOUSE)
        a |= INK_MOUSE;
    if (!(kinds & GSI_SHARE))
        a |= INO_TAKE;
    e = oodos_call(GS__IN_OPEN, a);
    if (e)
        return e;
    opened = 1;
    st.len = sizeof st;
    st.flags = GSI_SF_OPEN;
    clear_keys();
    st.dx = st.dy = 0;
    st.wheel = 0;
    head = kept = ring_lost = 0;
    read_status();
    return GS_OK;
}

unsigned gsi_close(void)
{
    if (!gs__inited)
        return GS_E_INIT;
    if (!opened)
        return GS_E_STATE;
    opened = 0;
    st.flags = 0;
    clear_keys();
    st.mods = st.buttons = 0;
    kept = 0;
    return oodos_call(GS__IN_CLOSE, 0);
}

static int16_t clamp(int32_t v, unsigned n)
{
    if (v < 0)
        return 0;
    if (v >= (int32_t)n)
        return (int16_t)(n ? n - 1 : 0);
    return (int16_t)v;
}

static void keep(const struct gsi_event *e)
{
    if (kept == RING) {         /* full: the oldest goes */
        head = (uint8_t)((head + 1) % RING);
        --kept;
        ring_lost = 1;
    }
    ring[(head + kept) % RING] = *e;
    ++kept;
}

static void take(const struct gsi_event *e)
{
    unsigned u;

    if (e->flags & GSI_EF_LOST) {
        clear_keys();
        read_status();
        st.flags |= GSI_SF_LOST;
    }
    switch (e->kind) {
    case GSI_EV_KEY:
        u = e->code;
        if (u < 256) {
            if (e->flags & GSI_EF_UP)
                st.keys[u >> 3] &= (uint8_t)~(1u << (u & 7));
            else
                st.keys[u >> 3] |= (uint8_t)(1u << (u & 7));
        }
        st.mods = e->mods;
        break;
    case GSI_EV_MOUSE:
        st.buttons = (uint8_t)e->code;
        st.dx += e->x;
        st.dy += e->y;
        st.wheel += e->z;
        st.mx = clamp((int32_t)st.mx + e->x, area_w);
        st.my = clamp((int32_t)st.my + e->y, area_h);
        break;
    case GSI_EV_DEVICE:
        st.devices = (uint8_t)e->code;
        if (!(st.devices & 1)) {        /* the keyboard gone: nothing on it is held */
            clear_keys();
            st.mods = 0;
        }
        if (!(st.devices & 2))          /* the mouse gone: nor its buttons */
            st.buttons = 0;
        break;
    }
    keep(e);
}

unsigned gsi_poll(struct gsi_state *in)
{
    struct in_read r;
    const uint8_t *from = (const uint8_t *)&st;
    uint8_t *to = (uint8_t *)in;
    unsigned e, i, n;

    if (!gs__inited)
        return GS_E_INIT;
    if (in && in->len < 2)
        return GS_E_BADARG;
    if (!opened) {
        e = gsi_open(GSI_KEYS | GSI_MOUSE);
        if (e)
            return e;
    }
    st.flags &= (uint16_t)~GSI_SF_LOST;
    st.dx = st.dy = 0;
    st.wheel = 0;
    do {
        r.len = sizeof r;
        r.flags = 0;
        r.buf = batch;
        r.max = BATCH;
        r.done = 0;
        e = oodos_callp(GS__IN_READ, &r);
        if (e)
            return e;
        for (i = 0; i < r.done; ++i)
            take(&batch[i]);
    } while (r.done == BATCH);
    st.ms = gsi_ms();
    st.frame = gs__frames;
    if (in) {
        n = in->len < sizeof st ? in->len : sizeof st;
        for (i = 2; i < n; ++i)
            to[i] = from[i];
        in->len = (uint16_t)n;
    }
    return GS_OK;
}

const struct gsi_state *gsi_state(void)
{
    st.len = sizeof st;
    return &st;
}

unsigned gsi_event(struct gsi_event *e)
{
    if (!kept)
        return 0;
    *e = ring[head];
    head = (uint8_t)((head + 1) % RING);
    --kept;
    if (ring_lost) {
        e->flags |= GSI_EF_LOST;
        ring_lost = 0;
    }
    return 1;
}

unsigned gsi_wait(unsigned ms)
{
    uint32_t end;
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (!opened) {
        e = gsi_open(GSI_KEYS | GSI_MOUSE);
        if (e)
            return e;
    }
    if (gs__caps.flags & GSC_INWAIT) {
        e = oodos_call(GS__IN_WAIT, ms);
        if (e)
            return e;
    } else {
        /* (before IN_WAIT: the queue looked at each 10 ms) */
        end = gsi_ms() + ms;
        for (;;) {
            struct in_status s;

            s.len = sizeof s;
            if (oodos_callp(GS__IN_STATUS, &s) || s.waiting || (int32_t)(end - gsi_ms()) <= 0)
                break;
            gsi_sleep(10);
        }
    }
    return gsi_poll(0);
}

unsigned gsi_mouse_area(unsigned width, unsigned height)
{
    if (!width || !height)
        return GS_E_BADARG;
    area_w = (uint16_t)width;
    area_h = (uint16_t)height;
    st.mx = clamp(st.mx, area_w);
    st.my = clamp(st.my, area_h);
    return GS_OK;
}

unsigned gsi_mouse_at(int x, int y)
{
    st.mx = clamp(x, area_w);
    st.my = clamp(y, area_h);
    return GS_OK;
}
