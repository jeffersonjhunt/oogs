/* gsn.c: OOGS's sound test program, GSN.816, linked with oogs.lib and run from the shell by test/oo2/test_sound.cpp
 * with a word saying what to do. Each step says "gsn: <what>" on the console and, where the test listens to the
 * card, waits for a key after saying it (the console's: GS opens the input device for the card's events alone, so
 * the console keeps its keys). Numbers are said in decimal. Its sounds are its own, made here: a square wave of 32
 * bytes, and a one-pattern MOD of it.
 *
 *   GSN effects  the square loaded as a looped sample and as a one-shot of 2 KB; the loop played in the middle at
 *                full volume ("centre", a key), hard left ("left", a key), hard right ("right", a key), in the
 *                middle at a quarter ("quiet", a key), each play's voice and gsn_playing said; stopped; the one-shot
 *                played and waited for (gsn_wait) until the card says its voice is done ("one-shot done 1")
 *   GSN music    the MOD loaded and played, looping ("music playing", a key), paused ("music paused", a key),
 *                resumed ("music resumed", a key), its volume 0 ("music volume", a key), stopped ("music
 *                stopped", a key); gsn_music_state said at each
 *   GSN stream   a stream of 16-bit mono PCM at 8,000 Hz, a ring of 8 KB and chunks of 4 KB: six chunks sent, each
 *                when the card asks for it (gsn_stream_need, waited for by gsn_wait), chunk k all 1000 x (k + 1);
 *                then its end, waited for until gsn_stream_state says ended; closed
 *   GSN big      SYSTEM:/GSNBIG.SMP, a sample of 144 KB (two banks and more; GSN's buffers are 4 KB), loaded from
 *                the file by gsn_sample_fload; its size, handle and the file's position said; played, its loop the
 *                last 16 KB, so it is heard only if they came ("big playing", a key)
 *   GSN shared   the card's events beside the program's input: gsn_open, then gsi_open (keys, taken from the
 *                console: the device opened afresh); the one-shot played and waited for by gsi_wait until gsi_event
 *                gives its VOICE_DONE ("input event 1", "input playing 0"); gsi_close (the device kept for the
 *                card's events alone); the one-shot again, waited for by gsn_wait ("after close done 1")
 *   GSN held     the caps' sound fields; gsn_open, and again (GS_E_STATE); GSN heldchild run (PROC_RUN) while this
 *                one holds the card; then gs_shutdown holding it, and SND_INFO's flags after
 *   GSN heldchild  gs_init and gsn_open: GS_E_HELD
 *
 * No printf (the C library's streams kept out): numbers by hand.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs.h>
#include <oodos.h>

#define OS_EXIT_   0x0001u
#define CON_OUT_   0x0100u
#define CON_IN_    0x0101u
#define FS_OPEN_   0x0304u
#define FS_CLOSE_  0x0305u
#define FS_SEEK_   0x0308u
#define PROC_RUN_  0x0400u
#define SND_INFO_  0x1100u

#define SQUARE 32u                              /* the square's bytes, 8-bit signed: half high, half low */
#define ONESHOT 2048u
#define MOD_BYTES (1084u + 1024u + SQUARE)      /* the MOD: its header, one pattern, one sample */
#define PERIOD 428u                             /* C-2 */
#define CHUNK 4096u
#define CHUNKS 6u
#define BIG 147456ul                            /* GSNBIG.SMP: 144 KB (mkbig.py) */
#define BIG_LOOP (BIG - 16384ul)

static void putc_(char c)
{
    oodos_call(CON_OUT_, (unsigned char)c);
}

static void puts_(const char *s)
{
    while (*s)
        putc_(*s++);
}

static void putn(unsigned long n)
{
    char b[11];
    int i = 0;

    do {
        b[i++] = (char)('0' + (unsigned)(n % 10u));
        n /= 10u;
    } while (n);
    while (i)
        putc_(b[--i]);
}

static void say(const char *what)
{
    puts_("gsn: ");
    puts_(what);
    puts_("\r\n");
}

static void sayn(const char *what, unsigned long n)
{
    puts_("gsn: ");
    puts_(what);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

static void wait_key(const char *what)
{
    say(what);
    oodos_call(CON_IN_, 0);
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* Stop with the error said, and the program's end with code 1. */
static void check(const char *what, unsigned e)
{
    if (e) {
        sayn(what, e);
        gs_shutdown();
        oodos_call(OS_EXIT_, 1);
    }
}

static uint8_t buf[CHUNK];
static uint8_t mod[MOD_BYTES];

static void start(void)
{
    check("init", gs_init(GS_VERSION, 0));
    check("open", gsn_open());
}

static void end(void)
{
    check("close", gsn_close());
    check("shutdown", gs_shutdown());
    say("closed");
}

static void square(uint8_t *to, unsigned n)
{
    unsigned i;

    for (i = 0; i < n; ++i)
        to[i] = (uint8_t)((i % SQUARE) < SQUARE / 2 ? 0x40 : 0xC0);
}

/* A sample's format: signed, 8,000 Hz, looped from `from` to `to` (0: none). */
static void format(struct gsn_sample *f, uint32_t from, uint32_t to)
{
    f->len = sizeof *f;
    f->flags = GSN_SIGNED;
    f->rate = 8000;
    f->loop_start = from;
    f->loop_end = to;
}

/* A play of s: its voice and gsn_playing said, then a key. */
static unsigned play(unsigned s, unsigned volume, unsigned pan, const char *what)
{
    unsigned v;

    check("play", gsn_play(s, volume, pan, 0, 1, &v));
    sayn("voice", v);
    sayn("playing", gsn_playing(v));
    wait_key(what);
    return v;
}

static void effects(void)
{
    struct gsn_sample f;
    unsigned loop, once, v, n;

    start();
    square(buf, ONESHOT);
    format(&f, 0, SQUARE);
    check("loop load", gsn_sample_load(&f, buf, SQUARE, &loop));
    format(&f, 0, 0);
    check("one-shot load", gsn_sample_load(&f, buf, ONESHOT, &once));
    v = play(loop, 255, 128, "centre");
    check("stop", gsn_stop(v));
    v = play(loop, 255, 0, "left");
    check("stop", gsn_stop(v));
    v = play(loop, 255, 255, "right");
    check("stop", gsn_stop(v));
    v = play(loop, 64, 128, "quiet");
    check("stop", gsn_stop(v));
    sayn("stopped playing", gsn_playing(v));
    check("one-shot", gsn_play(once, 255, 128, 0, 1, &v));
    for (n = 0; gsn_playing(v) && n < 100; ++n)
        check("wait", gsn_wait(1000));         /* (woken by the card's event) */
    sayn("one-shot done", !gsn_playing(v));
    end();
}

/* The MOD: a ProTracker file of 31 samples (M.K.), one position, one pattern; sample 1 the square, looped whole,
 * struck at row 0 on channels 1 and 2. */
static void make_mod(void)
{
    uint8_t *s = mod + 20, *row = mod + 1084;
    unsigned i;

    for (i = 0; i < MOD_BYTES; ++i)
        mod[i] = 0;
    mod[0] = 'G';
    mod[1] = 'S';
    mod[2] = 'N';
    s[23] = SQUARE / 2;                 /* its length in words, big-endian */
    s[25] = 64;                         /* its volume */
    s[29] = SQUARE / 2;                 /* its loop: from word 0, the whole of it */
    mod[950] = 1;                       /* one position, */
    mod[952] = 0;                       /*   pattern 0 */
    mod[1080] = 'M';
    mod[1081] = '.';
    mod[1082] = 'K';
    mod[1083] = '.';
    for (i = 0; i < 2; ++i) {
        row[i * 4 + 0] = (uint8_t)(PERIOD >> 8);
        row[i * 4 + 1] = (uint8_t)PERIOD;
        row[i * 4 + 2] = 0x10;          /* sample 1 */
    }
    square(mod + 1084 + 1024, SQUARE);
}

static void music_step(unsigned e, const char *what)
{
    check(what, e);
    sayn("state", gsn_music_state());
    wait_key(what);
}

static void music(void)
{
    unsigned m;

    start();
    make_mod();
    check("load", gsn_music_load(GSN_MOD, mod, MOD_BYTES, &m));
    sayn("music handle", m);
    music_step(gsn_music_play(m, GSN_LOOP, 0), "music playing");
    music_step(gsn_music_pause(), "music paused");
    music_step(gsn_music_resume(), "music resumed");
    music_step(gsn_music_volume(0), "music volume");
    check("volume", gsn_music_volume(255));
    music_step(gsn_music_stop(), "music stopped");
    end();
}

static void stream(void)
{
    struct gsn_stream f;
    unsigned s, k, i, n, fed = 0;
    uint32_t room;

    start();
    f.len = sizeof f;
    f.codec = GSN_PCM;
    f.format = GSN_16BIT;
    f.rate = 8000;
    f.prebuffer = 100;
    f.ring = 2ul * CHUNK;
    f.chunk = CHUNK;
    check("stream open", gsn_stream_open(&f, &s));
    sayn("stream handle", s);
    for (k = 0; k < CHUNKS; ++k) {
        for (n = 0; !gsn_stream_need(s, &room) && n < 100; ++n)
            check("wait", gsn_wait(1000));     /* (woken by the card's NEED) */
        if (!gsn_stream_need(s, &room))
            break;
        if (room < CHUNK)
            sayn("room short", room);
        for (i = 0; i < CHUNK; i += 2) {
            buf[i] = (uint8_t)(1000u * (k + 1));
            buf[i + 1] = (uint8_t)((1000u * (k + 1)) >> 8);
        }
        check("feed", gsn_stream_feed(s, buf, CHUNK));
        ++fed;
    }
    sayn("chunks", fed);
    check("end", gsn_stream_end(s));
    for (n = 0; gsn_stream_state(s) != GSN_ST_ENDED && n < 100; ++n)
        check("wait", gsn_wait(1000));
    sayn("stream ended", gsn_stream_state(s) == GSN_ST_ENDED);
    check("stream close", gsn_stream_close(s));
    end();
}

static void big(void)
{
    struct oodos_fs_open o;
    struct oodos_fs_seek k;
    struct gsn_sample f;
    unsigned fh, s, v;
    uint32_t n, at;

    start();
    o.len = sizeof o;
    o.mode = FSO_READ;
    o.path = "SYSTEM:/GSNBIG.SMP";
    check("file", oodos_callp(FS_OPEN_, &o));
    fh = oodos_a;
    format(&f, BIG_LOOP, BIG);
    check("fload", gsn_sample_fload(&f, fh, 0, &s, &n));
    sayn("big kb", n >> 10);
    sayn("big handle", s);
    k.len = sizeof k;
    k.handle = fh;
    k.offset = 0;
    k.whence = FSS_CUR;
    check("seek", oodos_callp(FS_SEEK_, &k));
    at = (uint32_t)oodos_x << 16 | oodos_a;
    sayn("big at end", at == BIG);
    oodos_call(FS_CLOSE_, fh);
    check("play", gsn_play(s, 255, 128, 0, 1, &v));
    wait_key("big playing");
    check("stop", gsn_stop(v));
    end();
}

/* Waited for, by gsi_wait, until gsi_event gives voice v's VOICE_DONE: 1, or 0 if it didn't come. */
static unsigned done_event(unsigned v)
{
    struct gsi_event e;
    const struct gsn_event *s = (const struct gsn_event *)&e;
    unsigned n;

    for (n = 0; n < 100; ++n) {
        while (gsi_event(&e))
            if (e.kind == GSI_EV_SOUND && s->event == GSN_EV_VOICE_DONE && s->data[0] == v)
                return 1;
        check("wait", gsi_wait(1000));
    }
    return 0;
}

static void shared(void)
{
    struct gsn_sample f;
    unsigned once, v, n;

    start();
    square(buf, ONESHOT);
    format(&f, 0, 0);
    check("load", gsn_sample_load(&f, buf, ONESHOT, &once));
    check("input", gsi_open(GSI_KEYS));
    check("play", gsn_play(once, 255, 128, 0, 1, &v));
    sayn("input event", done_event(v));
    sayn("input playing", gsn_playing(v));
    check("input close", gsi_close());
    check("play", gsn_play(once, 255, 128, 0, 1, &v));
    for (n = 0; gsn_playing(v) && n < 100; ++n)
        check("wait", gsn_wait(1000));
    sayn("after close done", !gsn_playing(v));
    end();
}

static void held(void)
{
    const struct gs_caps *c;
    struct oodos_proc_run r;
    struct {
        uint16_t len, flags;
    } si;

    check("init", gs_init(GS_VERSION, 0));
    c = gs_caps();
    sayn("caps sound", (c->flags & GSC_SOUND) != 0);
    sayn("caps snd iface", c->snd_iface);
    sayn("caps snd mem", c->snd_mem);
    sayn("caps snd mod", (c->snd_features & GSN_FT_MOD) != 0);
    sayn("caps snd free", c->snd_free > 0);
    sayn("open", gsn_open());
    sayn("again", gsn_open());
    r.len = sizeof r;
    r.flags = 0;
    r.path = "SYSTEM:/System/Commands/GSN.816";
    r.args = "heldchild";
    check("run", oodos_callp(PROC_RUN_, &r));
    sayn("child code", oodos_a);
    sayn("shutdown", gs_shutdown());
    si.len = sizeof si;
    check("info", oodos_callp(SND_INFO_, &si));
    sayn("after flags", si.flags);
    sayn("close after", gsn_close());
    say("closed");
}

static void heldchild(void)
{
    check("child init", gs_init(GS_VERSION, 0));
    sayn("child open", gsn_open());
    gs_shutdown();
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "effects"))
        effects();
    else if (same(w, "music"))
        music();
    else if (same(w, "stream"))
        stream();
    else if (same(w, "big"))
        big();
    else if (same(w, "shared"))
        shared();
    else if (same(w, "held"))
        held();
    else if (same(w, "heldchild"))
        heldchild();
    else
        say("what?");
    return 0;
}
