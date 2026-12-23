/* gst.c: OOGS's test program, GST.816, linked with oogs.lib and run from the shell by test/oo2/test_gs.cpp with a
 * word saying what to do. Each step says "gst: <what>" on the console (the terminal's cells keep it while GS holds
 * the display) and, where the test looks at the screen or the card, waits for a key after saying it. Numbers are
 * said in decimal.
 *
 *   GST caps      a version of another major refused (GS_E_VERSION); gs_init's caps, each field said; gs_init again
 *                 (GS_E_INIT); after gs_shutdown, a caps of 4 bytes: 4 filled, the rest untouched
 *   GST flip      640 x 480, two I8 buffers; a block of entry 1 uploaded into the back buffer at (100, 50), the flip
 *                 ("flip 1", a key); one of entry 2 into the new back at (300, 200), the flip ("flip 2", a key); each
 *                 flip's front and back handles and the frame count said; then gs_shutdown ("closed")
 *   GST palette   one buffer, blocks of entries 1-4 at (100 + 80i, 50); the flip ("palette set", a key); entry 1 by
 *                 gsd_palette24 from 128, 128, 128 (a key); the palette read back; entries 1-4 faded half way to
 *                 black (a key), all the way (a key); layer 1 a mono surface over the frame, an 8 x 16 block of 1s
 *                 at (200, 300) (a key), scrolled 8 left (a key), hidden (a key); then closed
 *   GST lock      two 640 x 480 I8 surfaces, A and B, too big for the aperture together: A locked and unlocked (kept
 *                 mapped), B locked (A unmapped to make room), A locked while B is (GS_E_APERTURE); B's handle said; a
 *                 pattern uploaded to rows 100-105 (row 102 crosses a bank) and downloaded again, and a rectangle
 *                 read at a pitch, each compared; "locked" and a key while the test reads the card's memory; closed
 *   GST modes     800 x 600, two buffers, their count and the front's handle said ("big", a key; a frame of 480,000
 *                 bytes doesn't fit the aperture beside the console's, so nothing is drawn into it here); 640 x 480
 *                 (the buffers freed by the change), two again, a block of entry 3 at that bottom right ("small", a
 *                 key); then closed
 *   GST wide      320 x 200 I8 buffers: on a card with WIDE256 and BANK, bitmap 256 WIDE, each buffer in a bank: its
 *                 config, size, bank and place said; rows 0-199 of the back written by a pointer's own sums (entry 1
 *                 at x 0, 2 at 160, 3 at 319), the flip ("wide", a key); on a card without, gsd_buffers's error
 *   GST pace      gsi_pace(35), two buffers, eight flips, the milliseconds each took after the one before; the count
 *   GST input     gsi_open(keys and the mouse), the mouse put at (320, 240), "input ready"; every event said as it
 *                 comes ("key U down|up [char C]", "mouse X+1000 Y+1000 B"), and at Enter's press the state area
 *                 ("held U...", "at X Y B"); Escape's press ends it: the device given back, IN_STATUS's owner said
 *   GST frees     one buffer, its handle kept; the same mode again (the buffer freed by it), and a 640 x 480 surface
 *                 made, whether it has the freed buffer's handle said, a block of entry 2 put in it ("remade", a key:
 *                 the test reads layer 0); a 64 x 64 surface more, gsd_close, gs_shutdown with the two left ("shut",
 *                 a key: the test reads the card's handles while GST still runs); "closed" with GS already ended
 *   GST checks    the refusals: gsi_pace before gs_init (GS_E_INIT), buffers with no display (GS_E_STATE), a mode
 *                 the card lacks (GS_E_NOMODE), a frame no layer shows (GS_E_FORMAT), a layer record too short for
 *                 its `which` (GS_E_BADARG), an upload past a surface's edge (GS_E_BADARG), an unlock not locked
 *                 (GS_E_STATE), a frame buffer given to gss_free (GS_E_STATE); gs_init after gs_shutdown (0)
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
#define IN_STATUS_ 0x1204u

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

static void line_start(const char *what)
{
    puts_("gst: ");
    puts_(what);
}

static void say(const char *what)
{
    line_start(what);
    puts_("\r\n");
}

static void sayn(const char *what, unsigned long n)
{
    line_start(what);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

/* Said, then a key waited for (the console's: GS hasn't the input device in these steps). */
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

static const uint16_t colours[4] = { 0x0F00, 0x00F0, 0x000F, 0x0FF0 }; /* entries 1-4: red, green, blue, yellow */
static uint8_t buf[640];
static uint8_t back[640];

static void fill(uint8_t v, unsigned n)
{
    unsigned i;

    for (i = 0; i < n; ++i)
        buf[i] = v;
}

/* A w x h block of entry v at (x, y) of s: one row of buf uploaded h times. */
static void block(gss_surface *s, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t v)
{
    struct gs_rect r;

    fill(v, w);
    r.x = (uint16_t)x;
    r.y = (uint16_t)y;
    r.w = (uint16_t)w;
    r.h = 1;
    for (; h; --h, ++r.y)
        check("block", gst_upload(s, &r, buf, 0));
}

static void start(void)
{
    struct gs_caps c;

    c.len = sizeof c;
    check("init", gs_init(GS_VERSION, &c));
}

static void screen(unsigned w, unsigned h, unsigned count)
{
    check("mode", gsd_mode(w, h));
    check("palette", gsd_palette(1, 4, colours));
    if (count)
        check("buffers", gsd_buffers(count, 0, 0, GS_I8));
}

static void closed(void)
{
    check("shutdown", gs_shutdown());
    say("closed");
}

/* ---- the steps ------------------------------------------------------------------------------------------------ */

static void caps(void)
{
    struct gs_caps c;
    struct gs_caps small;

    c.len = sizeof c;
    sayn("version refused", gs_init(GS_VERSION + 0x100u, &c));
    check("init", gs_init(GS_VERSION, &c));
    sayn("len", c.len);
    sayn("sizeof", sizeof c);
    sayn("version", c.version);
    sayn("os", c.os_version);
    sayn("flags", c.flags);
    sayn("vid iface", c.vid_iface);
    sayn("in iface", c.in_iface);
    sayn("tm iface", c.tm_iface);
    sayn("fw", c.vid_fw);
    sayn("features", c.vid_features);
    sayn("mem", c.vid_mem);
    sayn("ap", c.ap_base);
    sayn("apsize", c.ap_size);
    sayn("modes", c.modes);
    sayn("same", gs_caps()->flags == c.flags && gs_caps()->len == sizeof c);
    sayn("again", gs_init(GS_VERSION, &c));
    check("shutdown", gs_shutdown());
    small.len = 4;
    small.os_version = 0x5555;
    check("init 4", gs_init(GS_VERSION, &small));
    sayn("small", small.len);
    sayn("small version", small.version);
    sayn("small untouched", small.os_version == 0x5555);
    closed();
}

static void say_buffers(const char *what)
{
    line_start(what);
    puts_(" front ");
    putn(gsd_front()->handle);
    puts_(" back ");
    putn(gsd_back()->handle);
    puts_(" frame ");
    putn(gsi_frame());
    puts_("\r\n");
}

static void flip(void)
{
    start();
    screen(640, 480, 2);
    say_buffers("buffers");
    block(gsd_back(), 100, 50, 64, 32, 1);
    check("flip", gsd_flip());
    say_buffers("flipped 1");
    wait_key("flip 1");
    block(gsd_back(), 300, 200, 64, 32, 2);
    check("flip", gsd_flip());
    say_buffers("flipped 2");
    wait_key("flip 2");
    closed();
}

static void palette(void)
{
    static const uint8_t rgb24[3] = { 128, 128, 128 };
    static const uint16_t black[4] = { 0, 0, 0, 0 };
    uint16_t got[4];
    gss_surface *mono;
    struct gsd_layer l;
    struct gs_rect r;
    unsigned i;

    start();
    screen(640, 480, 1);
    sayn("one", gsd_front() == gsd_back());
    for (i = 0; i < 4; ++i)
        block(gsd_back(), 100 + 80 * i, 50, 64, 32, (uint8_t)(i + 1));
    check("flip", gsd_flip());
    wait_key("palette set");
    check("palette24", gsd_palette24(1, 1, rgb24));
    wait_key("palette24");
    check("palget", gsd_palette_get(1, 4, got));
    sayn("palget", got[0]);
    sayn("palget rest", got[1] == colours[1] && got[2] == colours[2] && got[3] == colours[3]);
    check("fade", gsd_fade(1, 4, colours, black, 128));
    wait_key("fade half");
    check("fade", gsd_fade(1, 4, colours, black, 256));
    wait_key("fade black");
    check("fade", gsd_fade(1, 4, colours, black, 0));

    /* layer 1: a mono surface over the frame, an 8 x 16 block of 1s at (200, 300) */
    check("mono", gss_alloc(640, 480, GS_I1, GSS_CLEAR, &mono));
    fill(0xFF, 16);             /* (16 rows of a byte, packed) */
    r.x = 200;
    r.y = 300;
    r.w = 8;
    r.h = 16;
    check("mono up", gst_upload(mono, &r, buf, 0));
    l.len = sizeof l;
    l.which = GSD_W_ON | GSD_W_CONFIG | GSD_W_MAP | GSD_W_SCROLL | GSD_W_PALOFS;
    l.on = 1;
    l.config = GSD_MONO;
    l.map = mono->handle;
    l.tile = 0;
    l.hscroll = l.vscroll = 0;
    l.palofs = 0;
    check("layer", gsd_layer(1, &l));
    wait_key("layer 1");
    check("scroll", gsd_scroll(1, 8, 0));
    wait_key("scrolled");
    check("show", gsd_show(1, 0));
    wait_key("hidden");
    closed();
}

static void lock(void)
{
    gss_surface *a, *b;
    struct gs_rect r;
    void *p;
    unsigned i, ok;

    start();
    screen(640, 480, 0);
    check("alloc a", gss_alloc(640, 480, GS_I8, GSS_CLEAR, &a));
    check("alloc b", gss_alloc(640, 480, GS_I8, GSS_CLEAR, &b));
    check("lock a", gss_lock(a, &p));
    sayn("a locked", a->locks == 1 && a->addr == p && (a->flags & GSS_MAPPED));
    check("unlock a", gss_unlock(a));
    sayn("a kept", a->locks == 0 && a->addr == 0 && (a->flags & GSS_MAPPED));
    check("lock b", gss_lock(b, &p));
    sayn("a unmapped", !(a->flags & GSS_MAPPED));
    sayn("lock a with b", gss_lock(a, &p));
    check("unlock b", gss_unlock(b));
    sayn("b", b->handle);
    sayn("pitch", b->pitch);

    /* rows 100-105 of B, each buf's 640 bytes (a pitch of 0 would want them packed: buf again for each row) */
    for (i = 0; i < 640; ++i)
        buf[i] = (uint8_t)(i * 5u + 1u);
    r.x = 0;
    r.w = 640;
    r.h = 1;
    for (r.y = 100; r.y < 106; ++r.y)
        check("up", gst_upload(b, &r, buf, 0));
    ok = 1;
    for (r.y = 100; r.y < 106; ++r.y) {
        check("down", gst_download(b, &r, back, 0));
        for (i = 0; i < 640; ++i)
            ok &= back[i] == buf[i];
    }
    sayn("rows same", ok);
    /* a 6 x 4 rectangle at (317, 101), read at a pitch of 8: bytes 6 and 7 of each row untouched */
    r.x = 317;
    r.y = 101;
    r.w = 6;
    r.h = 4;
    for (i = 0; i < 32; ++i)
        back[i] = 0xEE;
    check("down pitch", gst_download(b, &r, back, 8));
    ok = 1;
    for (i = 0; i < 32; ++i)
        ok &= (i % 8u) < 6 ? back[i] == buf[317 + i % 8u] : back[i] == 0xEE;
    sayn("pitch same", ok);
    wait_key("locked");
    closed();
}

static void modes(void)
{
    struct gsd_screen s;

    start();
    screen(800, 600, 2);
    s.len = sizeof s;
    check("info", gsd_info(&s));
    sayn("big buffers", s.buffers);
    sayn("big front", gsd_front()->handle);
    wait_key("big");
    check("mode", gsd_mode(640, 480));
    sayn("freed", gsd_back() == 0);
    check("buffers", gsd_buffers(2, 0, 0, GS_I8));
    block(gsd_back(), 640 - 16, 480 - 16, 16, 16, 3);
    check("flip", gsd_flip());
    wait_key("small");
    closed();
}

static void wide(void)
{
    struct gsd_screen s;
    gss_surface *b;
    uint8_t *p;
    unsigned y, e;

    start();
    screen(640, 480, 0);
    e = gsd_buffers(2, 320, 200, GS_I8);
    if (e) {
        sayn("wide refused", e);
        closed();
        return;
    }
    b = gsd_back();
    s.len = sizeof s;
    check("info", gsd_info(&s));
    sayn("config", s.config);
    sayn("width", b->width);
    sayn("height", b->height);
    sayn("bank", (b->flags & GSS_BANK) != 0);
    check("lock", gss_lock(b, (void **)&p));
    sayn("low", (unsigned)((uint32_t)p & 0xFFFFu));
    for (y = 0; y < 200; ++y) {
        p[y * 320u] = 1;
        p[y * 320u + 160u] = 2;
        p[y * 320u + 319u] = 3;
    }
    check("flip", gsd_flip());
    wait_key("wide");
    closed();
}

static void pace(void)
{
    uint32_t was, now;
    unsigned i;

    start();
    screen(640, 480, 2);
    check("pace", gsi_pace(35));
    check("flip", gsd_flip());
    was = gsi_ms();
    for (i = 0; i < 8; ++i) {
        check("flip", gsd_flip());
        now = gsi_ms();
        sayn("took", now - was);
        was = now;
    }
    sayn("frames", gsi_frame());
    closed();
}

static void input(void)
{
    struct gsi_event e;
    const struct gsi_state *st;
    unsigned u, run = 1;
    struct {
        uint16_t len, owner;
    } is;

    start();
    check("open", gsi_open(GSI_KEYS | GSI_MOUSE));
    check("at", gsi_mouse_at(320, 240));
    say("input ready");
    st = gsi_state();
    while (run) {
        check("wait", gsi_wait(1000));
        while (gsi_event(&e)) {
            if (e.kind == GSI_EV_KEY) {
                line_start("key ");
                putn(e.code);
                puts_(e.flags & GSI_EF_UP ? " up" : " down");
                if (e.flags & GSI_EF_CHAR) {
                    puts_(" char ");
                    putn(e.ch);
                }
                puts_("\r\n");
                if (!(e.flags & (GSI_EF_UP | GSI_EF_REPEAT)) && e.code == 0x28) {
                    /* the state area, by plain loads */
                    line_start("held");
                    for (u = 0; u < 256; ++u)
                        if (GSI_HELD(st, u)) {
                            putc_(' ');
                            putn(u);
                        }
                    puts_("\r\n");
                    line_start("at ");
                    putn((unsigned)st->mx);
                    putc_(' ');
                    putn((unsigned)st->my);
                    putc_(' ');
                    putn(st->buttons);
                    puts_("\r\n");
                }
                if (e.code == 0x29 && !(e.flags & GSI_EF_UP))
                    run = 0;
            } else if (e.kind == GSI_EV_MOUSE) {
                line_start("mouse ");
                putn((unsigned)(e.x + 1000));
                putc_(' ');
                putn((unsigned)(e.y + 1000));
                putc_(' ');
                putn(e.code);
                puts_("\r\n");
            }
        }
    }
    check("close", gsi_close());
    is.len = sizeof is;
    oodos_callp(IN_STATUS_, &is);
    sayn("owner", is.owner);
    closed();
}

/* The frame buffers freed while the display is held leave layer 0 naming nothing; the surfaces left after gsd_close
 * are freed by gs_shutdown. */
static void frees(void)
{
    gss_surface *s, *t;
    unsigned old;

    start();
    screen(640, 480, 1);
    old = gsd_front()->handle;
    check("mode", gsd_mode(640, 480));
    check("alloc", gss_alloc(640, 480, GS_I8, GSS_CLEAR, &s));
    sayn("same handle", s->handle == old);
    block(s, 0, 0, 64, 64, 2);
    wait_key("remade");
    check("alloc", gss_alloc(64, 64, GS_I8, 0, &t));
    check("close", gsd_close());
    check("shutdown", gs_shutdown());
    wait_key("shut");
    say("closed");
}

static void checks(void)
{
    gss_surface *s;
    struct gs_rect r;
    struct gsd_layer l;

    sayn("pace before", gsi_pace(35));
    start();
    sayn("buffers", gsd_buffers(2, 0, 0, GS_I8));
    sayn("nomode", gsd_mode(123, 45));
    screen(640, 480, 0);
    sayn("format", gsd_buffers(2, 100, 100, GS_I8));
    l.len = 2;
    l.which = GSD_W_ON;
    l.on = 1;
    sayn("layer len", gsd_layer(1, &l));
    check("alloc", gss_alloc(64, 64, GS_I8, 0, &s));
    r.x = 60;
    r.y = 0;
    r.w = 8;
    r.h = 1;
    sayn("edge", gst_upload(s, &r, buf, 0));
    sayn("unlock", gss_unlock(s));
    check("buffers", gsd_buffers(1, 0, 0, GS_I8));
    sayn("free frame", gss_free(gsd_back()));
    check("shutdown", gs_shutdown());
    sayn("init again", gs_init(GS_VERSION, 0));
    closed();
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "caps"))
        caps();
    else if (same(w, "flip"))
        flip();
    else if (same(w, "palette"))
        palette();
    else if (same(w, "lock"))
        lock();
    else if (same(w, "modes"))
        modes();
    else if (same(w, "wide"))
        wide();
    else if (same(w, "pace"))
        pace();
    else if (same(w, "input"))
        input();
    else if (same(w, "frees"))
        frees();
    else if (same(w, "checks"))
        checks();
    else
        say("what?");
    return 0;
}
