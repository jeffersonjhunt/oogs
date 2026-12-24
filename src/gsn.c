/* gsn.c: OOGS's sound, over OODOS's sound group (the OODOS 2.x Programmer's Guide, chapter 9), through the hardware
 * layer's sound entries. GS keeps what the card doesn't say when asked: which of the program's objects is what
 * (a table by handle), which voices its plays have (cleared by the card's VOICE_DONE and VOICE_STOLEN), the piece
 * of music last played, and its streams (each stream's need, set by the card's NEED). The card's events come by the
 * input device while the program has it open (gsi.c's gs__in_sound and gs__in_pump), to snd_event below; without
 * it, GS is in the polled mode, and reads the streams' state from the card at each gsn_poll (snd_lost).
 *
 * Effects: the card plays an effect by its number (0-255) in its sound bank, and a sample's effect names the
 * sample's handle. A program's handles are $0100-$01FF, 256 of them, so each sample has the effect of its handle's
 * low byte, defined when it is loaded: a play is one PLAY command.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs_int.h"

/* The card's commands (oo-2's hw/design.md, "Sound", "Commands"), SND_CMD's and SND_LOAD's ops. */
#define SOP_TUNE_LOAD     0x20u
#define SOP_TUNE_PLAY     0x21u
#define SOP_TUNE_STOP     0x22u
#define SOP_TUNE_PAUSE    0x23u
#define SOP_TUNE_RESUME   0x24u
#define SOP_TUNE_STATUS   0x25u
#define SOP_SAMPLE_LOAD   0x30u
#define SOP_EFFECT_DEF    0x31u
#define SOP_PLAY          0x33u
#define SOP_VOICE_STOP    0x34u
#define SOP_MUSIC_LOAD    0x40u
#define SOP_MUSIC_PLAY    0x41u
#define SOP_MUSIC_STOP    0x42u
#define SOP_MUSIC_PAUSE   0x43u
#define SOP_MUSIC_RESUME  0x44u
#define SOP_MUSIC_STATUS  0x45u
#define SOP_STREAM_OPEN   0x50u
#define SOP_STREAM_DATA   0x51u
#define SOP_STREAM_END    0x52u
#define SOP_STREAM_PAUSE  0x54u
#define SOP_STREAM_RESUME 0x55u
#define SOP_STREAM_STATUS 0x57u
#define SOP_STREAM_CLOSE  0x58u
#define SOP_VOLUME        0x70u
#define SOP_MIX           0x71u
#define SOP_MOD_LOAD      0x80u
#define SOP_MOD_PLAY      0x81u
#define SOP_MOD_STOP      0x82u
#define SOP_MOD_PAUSE     0x83u
#define SOP_MOD_RESUME    0x84u
#define SOP_MOD_STATUS    0x85u

/* OODOS's blocks and records, byte for byte: a size that differs doesn't compile. */
typedef char gs__snl_size[sizeof(struct gs__snd_load) == 26 ? 1 : -1];
typedef char gs__sni_size[sizeof(struct gs__snd_info) == 32 ? 1 : -1];
typedef char gs__ies_size[sizeof(struct gsn_event) == sizeof(struct gsi_event) ? 1 : -1];

#define E_BUSY 0x0006u          /* OODOS's: another program holds the card */
#define OBJ_FIRST 0x0100u       /* OODOS's handles: SND_OBJ_FIRST up, SND_OBJECTS (256) of them */
#define OBJECTS 256u
#define STREAMS 2u              /* the card's, open at once */

/* What each of the program's objects is (by its handle less OBJ_FIRST). */
#define K_NONE   0u
#define K_SAMPLE 4u             /* a one-shot */
#define K_STREAM 5u
#define K_LOOPED 6u             /* a sample with a loop */             /* (K_ for music are GSN_MOD, GSN_SID and GSN_NOTES, 1-3) */

static uint8_t held;
static uint8_t kinds[OBJECTS];
static uint8_t voices[32];      /* the voices GS's plays have, a bit each (1-255) */
static uint8_t loops[32];       /*   those playing a looped sample */
static uint16_t music;          /* the piece gsn_music_play last started, 0 none */
static uint8_t music_kind;

struct stream {
    uint16_t handle;            /* 0: free */
    uint8_t need;               /* the card asked, and nothing sent since */
    uint32_t room;              /*   the room it said */
    uint32_t ring, chunk;       /* as opened */
};
static struct stream streams[STREAMS];

/* ---- helpers --------------------------------------------------------------------------------------------------- */

static void zero(void *p, unsigned n)
{
    uint8_t *b = (uint8_t *)p;

    while (n--)
        *b++ = 0;
}

static void put16(uint8_t *at, unsigned v)
{
    at[0] = (uint8_t)v;
    at[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *at, uint32_t v)
{
    put16(at, (unsigned)v);
    put16(at + 2, (unsigned)(v >> 16));
}

static unsigned get16(const uint8_t *at)
{
    return at[0] | (unsigned)at[1] << 8;
}

static uint32_t get32(const uint8_t *at)
{
    return get16(at) | (uint32_t)get16(at + 2) << 16;
}

static unsigned cmd(unsigned op, const void *args, unsigned arglen)
{
    return gs__hw->snd_cmd(op, args, arglen, 0, 0, 0);
}

/* A command on one stream: its handle the arguments. */
static unsigned cmd_stream(unsigned op, unsigned h)
{
    uint8_t a[2];

    put16(a, h);
    return cmd(op, a, 2);
}

static unsigned kind_of(unsigned h)
{
    return h >= OBJ_FIRST && h < OBJ_FIRST + OBJECTS ? kinds[h - OBJ_FIRST] : K_NONE;
}

static void set_kind(unsigned h, unsigned k)
{
    if (h >= OBJ_FIRST && h < OBJ_FIRST + OBJECTS)
        kinds[h - OBJ_FIRST] = (uint8_t)k;
}

static struct stream *stream_of(unsigned h)
{
    unsigned i;

    for (i = 0; i < STREAMS; ++i)
        if (h && streams[i].handle == h)
            return &streams[i];
    return 0;
}

static void voice_off(unsigned v)
{
    voices[(v >> 3) & 31] &= (uint8_t)~(1u << (v & 7));
    loops[(v >> 3) & 31] &= (uint8_t)~(1u << (v & 7));
}

/* Every object, voice and stream forgotten: the card's state as SND_OPEN or SND_CLOSE leaves it. */
static void forget(void)
{
    zero(kinds, sizeof kinds);
    zero(voices, sizeof voices);
    zero(loops, sizeof loops);
    zero(streams, sizeof streams);
    music = 0;
    music_kind = 0;
}

/* ---- the card's events ----------------------------------------------------------------------------------------- */

/* A stream's need as its state says (STREAM_STATUS: +5-8 the bytes buffered): the card asks again for a chunk once
 * its ring has room for one, so a need lost with an event is found here. */
static void stream_check(struct stream *s)
{
    uint8_t a[2], r[21];
    unsigned n = sizeof r;
    uint32_t room;

    put16(a, s->handle);
    if (gs__hw->snd_cmd(SOP_STREAM_STATUS, a, 2, r, &n, 0) || n < 9)
        return;
    if (r[0] == GSN_ST_ENDED || r[0] >= GSN_ST_ERROR)
        return;
    room = s->ring - get32(r + 5);
    if (room >= s->chunk) {
        s->need = 1;
        s->room = room;
    }
}

/* Events lost (or none coming: the polled mode): what they would have said is read from the card. Each stream's
 * need, from its state. The card has no voice state to read: a one-shot's VOICE_DONE may have been lost, so its
 * voice is taken as done (a 0 too early does less harm than a 1 that never ends); a looped voice ends only by
 * gsn_stop or a theft, and is kept. (In the polled mode only the streams: no event was lost.) */
static void lost(unsigned voices_too)
{
    unsigned i;

    for (i = 0; i < STREAMS; ++i)
        if (streams[i].handle)
            stream_check(&streams[i]);
    if (voices_too)
        for (i = 0; i < sizeof voices; ++i)
            voices[i] &= loops[i];
}

static void snd_lost(void)
{
    lost(gs__in_events());
}

static void snd_event(const struct gsi_event *ge)
{
    const struct gsn_event *e = (const struct gsn_event *)ge;
    struct stream *s;

    switch (e->event) {
    case GSN_EV_VOICE_DONE:
    case GSN_EV_VOICE_STOLEN:
        voice_off(e->data[0]);
        break;
    case GSN_EV_NEED:
        s = stream_of(get16(e->data));
        if (s) {
            s->need = 1;
            s->room = get32(e->data + 2);
        }
        break;
    case GSN_EV_STREAM_ENDED:
        s = stream_of(get16(e->data));
        if (s)
            s->need = 0;
        break;
    case GSN_EV_LOST:
        lost(1);
        break;
    }
}

static void snd_shutdown(void)
{
    if (held)
        gsn_close();
}

/* ---- the card -------------------------------------------------------------------------------------------------- */

unsigned gsn_open(void)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (held)
        return GS_E_STATE;
    if (!(gs__caps.flags & GSC_SOUND))
        return GS_E_NODEV;
    e = gs__hw->snd_open();
    if (e == E_BUSY)
        return GS_E_HELD;
    if (e)
        return e;
    held = 1;
    forget();
    gs__hooks.snd_event = snd_event;
    gs__hooks.snd_lost = snd_lost;
    gs__hooks.snd_shutdown = snd_shutdown;
    gs__in_sound(1);            /* (by the program's input device, if it has it open: never opened for them) */
    return GS_OK;
}

unsigned gsn_events(void)
{
    return held && gs__in_events();
}

unsigned gsn_close(void)
{
    if (!held)
        return GS_E_STATE;
    gs__in_sound(0);
    held = 0;
    forget();
    return gs__hw->snd_close();
}

unsigned gsn_poll(void)
{
    unsigned e;

    if (!held)
        return GS_E_STATE;
    e = gs__in_pump();
    if (!gs__in_events())
        lost(0);        /* (the polled mode: the streams' state read instead) */
    return e;
}

unsigned gsn_wait(unsigned ms)
{
    if (!held)
        return GS_E_STATE;
    if (gs__in_events() && (gs__caps.flags & GSC_INWAIT))
        oodos_call(GS__IN_WAIT, ms);
    else
        gsi_sleep(ms);
    return gsn_poll();
}

unsigned gsn_volume(unsigned left, unsigned right)
{
    uint8_t a[2];

    if (!held)
        return GS_E_STATE;
    if (left > 255 || right > 255)
        return GS_E_BADARG;
    a[0] = (uint8_t)left;
    a[1] = (uint8_t)right;
    return cmd(SOP_VOLUME, a, 2);
}

unsigned gsn_mix(unsigned source, unsigned level)
{
    uint8_t a[2];

    if (!held)
        return GS_E_STATE;
    if (source > GSN_SRC_MOD || level > 255)
        return GS_E_BADARG;
    a[0] = (uint8_t)source;
    a[1] = (uint8_t)level;
    return cmd(SOP_MIX, a, 2);
}

unsigned gsn_free(unsigned h)
{
    struct stream *s;
    unsigned e;

    if (!held)
        return GS_E_STATE;
    e = gs__hw->snd_free(h);
    if (e)
        return e;
    set_kind(h, K_NONE);
    s = stream_of(h);
    if (s)
        s->handle = 0;
    if (music == h)
        music = 0;
    return GS_OK;
}

/* ---- loads ----------------------------------------------------------------------------------------------------- */

/* One of the card's loads, from memory (`file` 0) or from a file: *h the new object, of kind `k`. */
static unsigned load(unsigned op, const void *args, unsigned arglen, const void *data, unsigned file,
                     uint32_t bytes, unsigned k, unsigned *h, uint32_t *loaded)
{
    struct gs__snd_load b;
    unsigned obj, e;

    if (!held)
        return GS_E_STATE;
    if (!h || (!file && (!data || !bytes)))
        return GS_E_BADARG;
    b.op = (uint16_t)op;
    b.arglen = (uint16_t)arglen;
    b.args = args;
    b.from.data = data;
    b.length = bytes;
    e = gs__hw->snd_load(&b, file, &obj);
    if (e)
        return e;
    set_kind(obj, k);
    *h = obj;
    if (loaded)
        *loaded = b.length;
    return GS_OK;
}

/* SAMPLE_LOAD's arguments from a format: +6 the flags, +8-9 the rate, +10-13 and +14-17 the loop (OODOS fills the
 * handle and the length). */
static unsigned sample_args(const struct gsn_sample *f, uint32_t bytes, uint8_t *a)
{
    zero(a, 18);
    if (!f || f->len < sizeof *f || (f->flags & ~(GSN_SIGNED | GSN_ZEROS)))
        return GS_E_BADARG;
    if (f->loop_end && (f->loop_start >= f->loop_end || (bytes && f->loop_end > bytes)))
        return GS_E_BADARG;
    a[6] = (uint8_t)f->flags;
    put16(a + 8, f->rate);
    put32(a + 10, f->loop_start);
    put32(a + 14, f->loop_end);
    return GS_OK;
}

/* The sample's effect: its handle's low byte, the sample at its recorded rate, looped if it has a loop, held to its
 * end (or to VOICE_STOP, looped). If the card refuses it, the sample goes too. */
static unsigned define(unsigned h, const struct gsn_sample *f)
{
    uint8_t d[13];
    unsigned e;

    zero(d, sizeof d);
    d[0] = (uint8_t)h;
    d[1] = 1;                   /* a sample's */
    put16(d + 2, h);
    d[6] = f->loop_end ? 1 : 0;
    e = cmd(SOP_EFFECT_DEF, d, sizeof d);
    if (e) {
        gs__hw->snd_free(h);
        set_kind(h, K_NONE);
    }
    return e;
}

static unsigned sample(const struct gsn_sample *f, const void *data, unsigned file, uint32_t bytes,
                       unsigned *h, uint32_t *loaded)
{
    uint8_t a[18];
    unsigned e;

    e = sample_args(f, bytes, a);  /* (a file's 0, its rest: the loop checked by the card) */
    if (!e)
        e = load(SOP_SAMPLE_LOAD, a, sizeof a, data, file, bytes, f->loop_end ? K_LOOPED : K_SAMPLE, h, loaded);
    if (!e)
        e = define(*h, f);
    return e;
}

unsigned gsn_sample_load(const struct gsn_sample *fmt, const void *data, uint32_t bytes, unsigned *s)
{
    return sample(fmt, data, 0, bytes, s, 0);
}

unsigned gsn_sample_fload(const struct gsn_sample *fmt, unsigned file, uint32_t bytes, unsigned *s,
                          uint32_t *loaded)
{
    if (!file)
        return GS_E_BADARG;
    return sample(fmt, 0, file, bytes, s, loaded);
}

static unsigned music_op(unsigned kind)
{
    switch (kind) {
    case GSN_MOD:
        return SOP_MOD_LOAD;
    case GSN_SID:
        return SOP_TUNE_LOAD;
    case GSN_NOTES:
        return SOP_MUSIC_LOAD;
    }
    return 0;
}

unsigned gsn_music_load(unsigned kind, const void *data, uint32_t bytes, unsigned *m)
{
    if (!music_op(kind))
        return held ? GS_E_BADARG : GS_E_STATE;
    return load(music_op(kind), 0, 0, data, 0, bytes, kind, m, 0);
}

unsigned gsn_music_fload(unsigned kind, unsigned file, uint32_t bytes, unsigned *m, uint32_t *loaded)
{
    if (!music_op(kind) || !file)
        return held ? GS_E_BADARG : GS_E_STATE;
    return load(music_op(kind), 0, 0, 0, file, bytes, kind, m, loaded);
}

/* ---- effects --------------------------------------------------------------------------------------------------- */

unsigned gsn_play(unsigned s, unsigned volume, unsigned pan, int cents, unsigned priority, unsigned *voice)
{
    uint8_t a[7];
    uint8_t v = 0;
    unsigned n = 1, e, k;

    if (!held)
        return GS_E_STATE;
    k = kind_of(s);
    if ((k != K_SAMPLE && k != K_LOOPED) || volume > 255 || pan > 255 || priority > 3)
        return GS_E_BADARG;
    a[0] = (uint8_t)s;          /* its effect */
    a[1] = (uint8_t)volume;
    a[2] = (uint8_t)pan;
    a[3] = (uint8_t)priority;
    put16(a + 4, (unsigned)cents);
    a[6] = 2;                   /* the ES5503 */
    e = gs__hw->snd_cmd(SOP_PLAY, a, sizeof a, &v, &n, 0);
    if (e)
        return e;
    /* The card's events before its reply are in the input queue now: a voice stolen for this play, or the DONE of
     * this voice's last play, among them. Read them first, so they aren't taken for this play's. The order is
     * OODOS's: the card's ring is one queue of events and replies in the order they came (oo-2's hw/design.md, the
     * device protocol), and while SND_CMD waits for the reply, dp.s's dp_wait reads the ring in order and hands each
     * event before the reply to sound.s's sn_pass, which puts it in the input queue (oodos at OODOS_PIN: dp.s line
     * 209, `@next: jsr sn_pass`; sound.s lines 26-29, the handler and dp_wait one reader at a time). Events from
     * before the command were the handler's (sn_drain), queued already. */
    gs__in_pump();
    if (v) {
        voices[v >> 3] |= (uint8_t)(1u << (v & 7));
        if (k == K_LOOPED)
            loops[v >> 3] |= (uint8_t)(1u << (v & 7));
        else
            loops[v >> 3] &= (uint8_t)~(1u << (v & 7));
    }
    if (voice)
        *voice = v;
    return GS_OK;
}

unsigned gsn_stop(unsigned voice)
{
    uint8_t a[1];
    unsigned e;

    if (!held)
        return GS_E_STATE;
    if (voice > 255)
        return GS_E_BADARG;
    a[0] = (uint8_t)voice;
    e = cmd(SOP_VOICE_STOP, a, 1);
    if (!e) {
        if (voice)
            voice_off(voice);
        else {
            zero(voices, sizeof voices);
            zero(loops, sizeof loops);
        }
    }
    return e;
}

unsigned gsn_playing(unsigned voice)
{
    if (!held || !voice || voice > 255)
        return 0;
    return (voices[voice >> 3] >> (voice & 7)) & 1;
}

/* ---- music ----------------------------------------------------------------------------------------------------- */

unsigned gsn_music_play(unsigned m, unsigned flags, unsigned from)
{
    uint8_t a[11];
    unsigned k, e;

    if (!held)
        return GS_E_STATE;
    k = kind_of(m);
    if (k < GSN_MOD || k > GSN_NOTES || (flags & ~GSN_LOOP) || from > 255)
        return GS_E_BADARG;
    if (music)                  /* one piece at a time: the last stopped first, whatever its kind */
        gsn_music_stop();
    zero(a, sizeof a);
    put16(a, m);
    switch (k) {
    case GSN_MOD:
        a[2] = (uint8_t)from;                   /* the first position */
        a[3] = (flags & GSN_LOOP) ? 1 : 0;      /* LOOP */
        e = cmd(SOP_MOD_PLAY, a, 11);
        break;
    case GSN_SID:
        a[2] = (uint8_t)from;                   /* the song: 0 the file's start song */
        e = cmd(SOP_TUNE_PLAY, a, 10);
        break;
    default:
        e = cmd(SOP_MUSIC_PLAY, a, 3);
        break;
    }
    if (!e) {
        music = (uint16_t)m;
        music_kind = (uint8_t)k;
    }
    return e;
}

/* The piece's command of three: MOD's, a tune's, note music's. */
static unsigned music_cmd(unsigned mod, unsigned tune, unsigned notes)
{
    if (!held)
        return GS_E_STATE;
    if (!music)
        return GS_E_STATE;
    return cmd(music_kind == GSN_MOD ? mod : music_kind == GSN_SID ? tune : notes, 0, 0);
}

unsigned gsn_music_pause(void)
{
    return music_cmd(SOP_MOD_PAUSE, SOP_TUNE_PAUSE, SOP_MUSIC_PAUSE);
}

unsigned gsn_music_resume(void)
{
    return music_cmd(SOP_MOD_RESUME, SOP_TUNE_RESUME, SOP_MUSIC_RESUME);
}

unsigned gsn_music_stop(void)
{
    return music_cmd(SOP_MOD_STOP, SOP_TUNE_STOP, SOP_MUSIC_STOP);
}

unsigned gsn_music_volume(unsigned level)
{
    unsigned e;

    e = gsn_mix(GSN_SRC_TUNES, level);
    if (!e)
        e = gsn_mix(GSN_SRC_NOTES, level);
    if (!e && (gs__caps.snd_features & GSN_FT_MOD))
        e = gsn_mix(GSN_SRC_MOD, level);
    return e;
}

unsigned gsn_music_state(void)
{
    uint8_t r[24];
    unsigned n = sizeof r;

    if (!held || !music)
        return GSN_STOPPED;
    switch (music_kind) {
    case GSN_MOD:   /* MOD_STATUS: +0 0 stopped, 1 playing, 2 paused, 3 ended; +2-3 the MOD */
        if (gs__hw->snd_cmd(SOP_MOD_STATUS, 0, 0, r, &n, 0) || n < 4 || get16(r + 2) != music)
            return GSN_STOPPED;
        return r[0] <= GSN_ENDED ? r[0] : GSN_STOPPED;
    case GSN_SID:   /* TUNE_STATUS: +0 0 stopped, 1 starting, 2 playing, 3 paused, 4 stalled, 5 jammed, 6 ended */
        if (gs__hw->snd_cmd(SOP_TUNE_STATUS, 0, 0, r, &n, 0) || n < 4 || get16(r + 2) != music)
            return GSN_STOPPED;
        switch (r[0]) {
        case 1:
        case 2:
        case 4:
            return GSN_PLAYING;
        case 3:
            return GSN_PAUSED;
        case 5:
        case 6:
            return GSN_ENDED;
        }
        return GSN_STOPPED;
    }
    /* MUSIC_STATUS: +0 0 stopped, 1 playing, 2 paused */
    if (gs__hw->snd_cmd(SOP_MUSIC_STATUS, 0, 0, r, &n, 0) || n < 1)
        return GSN_STOPPED;
    return r[0] <= GSN_PAUSED ? r[0] : GSN_STOPPED;
}

/* ---- streams --------------------------------------------------------------------------------------------------- */

unsigned gsn_stream_open(const struct gsn_stream *f, unsigned *h)
{
    struct stream *s;
    uint8_t a[15];
    unsigned obj, e;

    if (!held)
        return GS_E_STATE;
    if (!f || !h || f->len < sizeof *f || f->codec > GSN_MP3 || (f->format & ~(GSN_STEREO | GSN_16BIT)) ||
        f->chunk > 0xFFFFFFul)
        return GS_E_BADARG;
    for (s = streams; s < streams + STREAMS && s->handle; ++s)
        ;
    if (s == streams + STREAMS)
        return GS_E_FULL;       /* (the card's two) */
    zero(a, sizeof a);
    a[2] = f->codec;
    put16(a + 3, f->rate);
    a[5] = f->format;
    put32(a + 6, f->ring);
    put16(a + 10, (unsigned)f->chunk);
    a[12] = (uint8_t)(f->chunk >> 16);
    put16(a + 13, f->prebuffer);
    /* (OODOS's handle at +0, and back in A) */
    e = gs__hw->snd_cmd(SOP_STREAM_OPEN, a, sizeof a, 0, 0, &obj);
    if (e)
        return e;
    s->handle = (uint16_t)obj;
    s->need = 0;
    s->room = 0;
    s->ring = f->ring;
    s->chunk = f->chunk ? f->chunk : 32768ul;
    set_kind(obj, K_STREAM);
    *h = obj;
    return GS_OK;
}

unsigned gsn_stream_need(unsigned h, uint32_t *room)
{
    struct stream *s = held ? stream_of(h) : 0;

    if (!s || !s->need)
        return 0;
    if (room)
        *room = s->room;
    return 1;
}

static unsigned feed(unsigned h, const void *data, unsigned file, uint32_t bytes, uint32_t *loaded)
{
    struct stream *s = held ? stream_of(h) : 0;
    uint8_t a[2];
    unsigned none, e;

    if (!held)
        return GS_E_STATE;
    if (!s || (s->need && bytes > s->room))
        return GS_E_BADARG;
    put16(a, h);
    e = load(SOP_STREAM_DATA, a, 2, data, file, bytes, K_NONE, &none, loaded);  /* (A 0: no object made) */
    /* Answered: the card's next NEED comes after this chunk, read at a later poll. Refused, the need stands (the
     * card asks once until a chunk comes). */
    if (!e)
        s->need = 0;
    return e;
}

unsigned gsn_stream_feed(unsigned h, const void *data, uint32_t bytes)
{
    return feed(h, data, 0, bytes, 0);
}

unsigned gsn_stream_ffeed(unsigned h, unsigned file, uint32_t bytes, uint32_t *loaded)
{
    if (!file)
        return held ? GS_E_BADARG : GS_E_STATE;
    return feed(h, 0, file, bytes, loaded);
}

static unsigned stream_cmd(unsigned op, unsigned h)
{
    if (!held)
        return GS_E_STATE;
    if (!stream_of(h))
        return GS_E_BADARG;
    return cmd_stream(op, h);
}

unsigned gsn_stream_end(unsigned h)
{
    return stream_cmd(SOP_STREAM_END, h);
}

unsigned gsn_stream_pause(unsigned h)
{
    return stream_cmd(SOP_STREAM_PAUSE, h);
}

unsigned gsn_stream_resume(unsigned h)
{
    return stream_cmd(SOP_STREAM_RESUME, h);
}

unsigned gsn_stream_close(unsigned h)
{
    struct stream *s;
    unsigned e = stream_cmd(SOP_STREAM_CLOSE, h);

    if (!e) {                   /* (OODOS frees its handle with it) */
        s = stream_of(h);
        s->handle = 0;
        set_kind(h, K_NONE);
    }
    return e;
}

unsigned gsn_stream_state(unsigned h)
{
    uint8_t a[2], r[21];
    unsigned n = sizeof r;

    if (!held || !stream_of(h))
        return GSN_ST_IDLE;
    put16(a, h);
    if (gs__hw->snd_cmd(SOP_STREAM_STATUS, a, 2, r, &n, 0) || n < 1)
        return GSN_ST_IDLE;
    return r[0];
}
