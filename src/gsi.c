/* gsi.c: OOGS's input and timing. The state area is GS's own, brought up to date at each gsi_poll from the events
 * in OODOS's input queue (IN_READ), which are kept in a ring for gsi_event; the clock is OODOS's TM_MS; the frame
 * counter counts gsd_flip's flips; the pace is a due time for each frame, waited for (TM_SLEEP) before the flip.
 *
 * (G4) The input device also carries the sound card's events, for gsn while it holds the card: GS opens the device
 * for them alone when the program hasn't (without INO_TAKE, so the console keeps its keys), and keeps them on when
 * the program opens or closes it. Events are read whenever GS needs them (gs__in_pump), so the mouse's movement is
 * gathered until the poll that reports it.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

uint32_t gs__frames;

#define INK_KEY    0x01u
#define INK_MOUSE  0x02u
#define INK_DEVICE 0x08u
#define INK_SOUND  0x20u
#define INO_TAKE   0x0100u
#define IEK_SOUND  6u
#define IEF_LOST   0x80u

#define RING 64u                /* events kept for gsi_event */
#define BATCH 8u                /* events read a call */

static struct gsi_state st;
static uint8_t opened;          /* the program opened the input device (gsi_open) */
static uint8_t dev;             /* OODOS has the device open for GS: the program's, or (G4) the sound card's events */
static uint16_t dev_kinds;      /*   its kinds and INO_TAKE, as GS opened or enabled it */
static uint8_t snd_want;        /* (G4) gsn holds the sound card and wants its events */
static struct gsi_event ring[RING];
static uint8_t head, kept, ring_lost;
static struct gsi_event batch[BATCH];
static uint16_t area_w = 640, area_h = 480;
static int16_t acc_dx, acc_dy;  /* the mouse's movement and the losses read since the last poll: events may be read */
static int8_t acc_wheel;        /*   between polls too (gs__in_pump, for the sound card's) */
static uint8_t acc_lost;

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

/* The device opened for GS with `kinds` (INK_ and INO_TAKE). */
static unsigned dev_open(unsigned kinds)
{
    unsigned e = oodos_call(GS__IN_OPEN, kinds);

    if (!e) {
        dev = 1;
        dev_kinds = (uint16_t)kinds;
    }
    return e;
}

static unsigned dev_close(void)
{
    dev = 0;
    dev_kinds = 0;
    return oodos_call(GS__IN_CLOSE, 0);
}

/* The device's kinds changed, INO_TAKE kept as it was opened. */
static unsigned dev_enable(unsigned kinds)
{
    unsigned e = oodos_call(GS__IN_ENABLE, kinds & 0xFFu);

    if (!e)
        dev_kinds = (uint16_t)((dev_kinds & INO_TAKE) | (kinds & 0xFFu));
    return e;
}

/* (G4) The device reopened (INO_TAKE changes only at an open): the sound card's events since the last read are
 * gone, so gsn reads what it needs from the card. */
static unsigned dev_reopen(unsigned kinds)
{
    unsigned e;

    if (dev)
        dev_close();
    e = dev_open(kinds);
    if (e && snd_want && (kinds & 0xFFu) != INK_SOUND)
        dev_open(INK_SOUND);    /* (the program's refused: the card's events kept) */
    if (snd_want && gs__hooks.snd_lost)
        gs__hooks.snd_lost();
    return e;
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
    if (snd_want)
        a |= INK_SOUND;
    if (!dev)
        e = dev_open(a);
    else if ((a & INO_TAKE) != (dev_kinds & INO_TAKE))
        e = dev_reopen(a);      /* (open for the sound card's events alone) */
    else
        e = dev_enable(a);
    if (e)
        return e;
    opened = 1;
    st.len = sizeof st;
    st.flags = GSI_SF_OPEN;
    clear_keys();
    st.dx = st.dy = 0;
    st.wheel = 0;
    acc_dx = acc_dy = 0;
    acc_wheel = 0;
    acc_lost = 0;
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
    if (!snd_want)
        return dev_close();
    /* (G4) the device kept for the sound card's events alone */
    if (dev_kinds & INO_TAKE)
        return dev_reopen(INK_SOUND);
    return dev_enable(INK_SOUND);
}

unsigned gs__in_sound(unsigned on)
{
    snd_want = (uint8_t)(on != 0);
    if (on) {
        if (!dev)
            return dev_open(INK_SOUND);
        return dev_enable(dev_kinds | INK_SOUND);
    }
    if (!dev)
        return GS_OK;
    if (!opened)
        return dev_close();
    return dev_enable(dev_kinds & (uint16_t)~INK_SOUND);
}

unsigned gs__in_events(void)
{
    return dev && (dev_kinds & INK_SOUND);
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
        acc_lost = 1;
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
        acc_dx += e->x;
        acc_dy += e->y;
        acc_wheel += e->z;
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

/* Every event waiting read: the sound card's to gsn (and kept for gsi_event while the program has the device), the
 * rest into the area. */
unsigned gs__in_pump(void)
{
    struct in_read r;
    unsigned i, e;

    if (!dev)
        return GS_OK;
    do {
        r.len = sizeof r;
        r.flags = 0;
        r.buf = batch;
        r.max = BATCH;
        r.done = 0;
        e = oodos_callp(GS__IN_READ, &r);
        if (e)
            return e;
        for (i = 0; i < r.done; ++i) {
            const struct gsi_event *ev = &batch[i];

            if ((ev->flags & IEF_LOST) && snd_want && gs__hooks.snd_lost)
                gs__hooks.snd_lost();
            if (ev->kind == IEK_SOUND) {
                if (snd_want && gs__hooks.snd_event)
                    gs__hooks.snd_event(ev);
                if (opened) {
                    if (ev->flags & GSI_EF_LOST)
                        take(ev);        /* (the loss is the keys' too) */
                    else
                        keep(ev);
                }
            } else if (opened)
                take(ev);
        }
    } while (r.done == BATCH);
    return GS_OK;
}

unsigned gsi_poll(struct gsi_state *in)
{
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
    e = gs__in_pump();
    if (e)
        return e;
    st.flags &= (uint16_t)~GSI_SF_LOST;
    if (acc_lost)
        st.flags |= GSI_SF_LOST;
    st.dx = acc_dx;
    st.dy = acc_dy;
    st.wheel = acc_wheel;
    acc_dx = acc_dy = 0;
    acc_wheel = 0;
    acc_lost = 0;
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
