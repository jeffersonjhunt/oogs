/* gsg.c: OOGS's drawing test program, GSG.816, linked with oogs.lib and run from the shell by test/oo2/test_draw.cpp
 * with a word saying what to do. Each step says "gsg: <what>" on the console (the terminal's cells keep it while GS
 * holds the display) and, where the test looks at the screen or the card, waits for a key after saying it. Numbers
 * are said in decimal. Each step but `refusals` draws on 640 x 480 with one I8 frame buffer, its handle said as
 * "frame", entries 1-4 red, green, blue and yellow.
 *
 *   GSG list      GS's own list: the frame cleared; a 40 x 20 fill of 1 at (100, 50); a 30 x 20 outline of 2 at
 *                 (200, 50); a line of 3 from (300, 50) to (339, 89); fills of 4 at (-10, -10) and (630, 470), 30 x 30
 *                 each, clipped; "Hi!" at (400, 50) in the console's font, 4 on 1; a 24 x 16 fill of 2 at (400, 80)
 *                 and "Hi!" over it with GSL_TRANSP; the commands queued and left after the submit said ("list", a key)
 *   GSG blit      a 32 x 32 I8 picture, p(x, y) = 0 where (x + y) % 7 is 0, else 5 + (3x + y) % 10, uploaded to a
 *                 surface, and a 16 x 8 I1 one, rows $F0 $0F alternately; on a frame cleared to 1: the picture copied
 *                 to (100, 100), keyed on 0 to (200, 100), its rectangle (8, 8, 16, 16) to (300, 100), copied to
 *                 (-8, 200) and (620, 470), clipped; the I1 picture expanded 2 on 3 to (400, 100) and 2 on nothing
 *                 (GSL_KEY) to (400, 120); the picture XORed onto (500, 100); the frame's (100, 100, 32, 32) copied
 *                 to (100, 300) ("blit", a key)
 *   GSG full      a 64-byte list of the program's: twenty 8 x 8 fills of 2 along row 400, the list sent each time it
 *                 fills; a 64-byte GSL_KEEP list: 8 x 8 fills of 3 at (10i, 420) until one is refused (its error and
 *                 i said), the submit's error, the count kept; row 420 cleared by GS's own list; the kept list sent
 *                 again ("full", a key)
 *   GSG refusals  a list begun with no display (GS_E_STATE); then a surface locked and named (GS_E_STATE), a blit's
 *                 flags out of range (GS_E_BADARG); a list of a fill of 1 at (0, 0), a copy of an I8 picture to an
 *                 I4 surface (the card refuses), a fill of 2 at (20, 0): the submit's error; a list with a refused
 *                 queue call and a fill of 3 at (40, 0): the submit's error ("refusals", a key)
 *   GSG text      a 2,400 x 16 I8 surface, its handle said as "surface"; OO Term 8x16 opened (its handle, width and
 *                 height said); 300 characters, code 32 + i % 95, from (0, 0), 1 on 2: the commands said (two), the
 *                 width (gsp_text_width); the font closed ("text", a key)
 *   GSG sprites   a 256 x 16 I8 image surface: bank 0 four 16 x 16 images at 8 bits, image k's left half entry
 *                 1 + k % 4 and its right half 1 + (k + 1) % 4; bank 1 one 8 x 8 image at 4 bits, every pixel 3, at
 *                 unit 4. Sprite 0 bank 0 image 0 at (50, 40), sprite 1 bank 1 at (100, 40), both in front: sent at
 *                 the flip ("sprites", a key); sprite 0 turned left to right ("flipped", a key); an animation of
 *                 images 0-3, two frames each, moved on 5 frames ("animated", playing said, a key), 10 more ("ended",
 *                 playing said, a key); sprite 0 at x -8 ("edge", a key); both hidden ("hidden", a key)
 *   GSG tiles     an 8 x 32 I8 tile surface: tile t every pixel t (0-3); a tile layer on layer 1, 8 bits, a 64 x 64
 *                 map; tile 2 put at (0, 0) ("tile put", a key); a world of 100 x 50, entry (c, r) tile
 *                 1 + (c + 2r) % 3, viewed from (0, 0), (12, 0), (300, 100), (40, 20) and (700, 150), each said as
 *                 "view X Y" with a key; the layer freed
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
    puts_("gsg: ");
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

/* Said, then a key waited for (the console's: GS hasn't the input device here). */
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

static void start(void)
{
    check("init", gs_init(GS_VERSION, 0));
}

/* 640 x 480, one I8 buffer, its handle said. */
static gss_surface *screen(void)
{
    gss_surface *f;

    check("mode", gsd_mode(640, 480));
    check("palette", gsd_palette(1, 4, colours));
    check("buffers", gsd_buffers(1, 0, 0, GS_I8));
    f = gsd_back();
    sayn("frame", f->handle);
    return f;
}

static void closed(void)
{
    check("shutdown", gs_shutdown());
    say("closed");
}

static gss_surface *surface(unsigned w, unsigned h, unsigned format)
{
    gss_surface *s;

    check("alloc", gss_alloc(w, h, format, GSS_CLEAR, &s));
    return s;
}

static struct gs_rect *rect(unsigned x, unsigned y, unsigned w, unsigned h)
{
    static struct gs_rect r;

    r.x = (uint16_t)x;
    r.y = (uint16_t)y;
    r.w = (uint16_t)w;
    r.h = (uint16_t)h;
    return &r;
}

/* ---- the steps ------------------------------------------------------------------------------------------------ */

static void list(void)
{
    start();
    screen();
    check("begin", gsl_begin(0));
    check("clear", gsl_clear(0));
    check("fill", gsl_fill(100, 50, 40, 20, 1));
    check("rect", gsl_rect(200, 50, 30, 20, 2));
    check("line", gsl_line(300, 50, 339, 89, 3));
    check("corner", gsl_fill(-10, -10, 30, 30, 4));
    check("corner2", gsl_fill(630, 470, 30, 30, 4));
    check("text", gsl_text(400, 50, 0, 4, 1, 0, "Hi!"));
    check("under", gsl_fill(400, 80, 24, 16, 2));
    check("transp", gsl_text(400, 80, 0, 4, 1, GSL_TRANSP, "Hi!"));
    sayn("queued", gsl_current()->count);
    check("submit", gsl_submit(GSL_WAIT));
    sayn("left", gsl_current()->count);
    check("wait", gsl_wait());
    wait_key("list");
    closed();
}

static uint8_t pic[32 * 32];
static const uint8_t ones[16] = { 0xF0, 0xF0, 0x0F, 0x0F, 0xF0, 0xF0, 0x0F, 0x0F,
                                  0xF0, 0xF0, 0x0F, 0x0F, 0xF0, 0xF0, 0x0F, 0x0F };

static void blit(void)
{
    gss_surface *f, *img, *mono;
    unsigned x, y;

    start();
    f = screen();
    for (y = 0; y < 32; ++y)
        for (x = 0; x < 32; ++x)
            pic[y * 32 + x] = (uint8_t)((x + y) % 7 ? 5 + (3 * x + y) % 10 : 0);
    img = surface(32, 32, GS_I8);
    check("upload", gst_upload(img, rect(0, 0, 32, 32), pic, 0));
    mono = surface(16, 8, GS_I1);
    check("upload1", gst_upload(mono, rect(0, 0, 16, 8), ones, 0));
    check("begin", gsl_begin(0));
    check("clear", gsl_clear(1));
    check("copy", gsl_copy(img, rect(0, 0, 32, 32), 100, 100));
    check("keyed", gsl_keyed(img, rect(0, 0, 32, 32), 200, 100, 0));
    check("part", gsl_copy(img, rect(8, 8, 16, 16), 300, 100));
    check("left", gsl_copy(img, rect(0, 0, 32, 32), -8, 200));
    check("right", gsl_copy(img, rect(0, 0, 32, 32), 620, 470));
    check("expand", gsl_blit(mono, rect(0, 0, 16, 8), 400, 100, GSL_EXPAND, 0, 2, 3));
    check("expandkey", gsl_blit(mono, rect(0, 0, 16, 8), 400, 120, GSL_EXPAND | GSL_KEY, 0, 2, 0));
    check("xor", gsl_blit(img, rect(0, 0, 32, 32), 500, 100, GSL_XOR, 0, 0, 0));
    check("self", gsl_copy(f, rect(100, 100, 32, 32), 100, 300));
    check("submit", gsl_submit(GSL_WAIT));
    wait_key("blit");
    closed();
}

static uint8_t small_buf[64];
static uint8_t keep_buf[64];

static void full(void)
{
    struct gsl_list l, k;
    unsigned i, e;

    start();
    screen();
    l.len = sizeof l;
    k.len = sizeof k;
    check("init", gsl_init(&l, small_buf, sizeof small_buf, 0));
    check("select", gsl_select(&l));
    check("begin", gsl_begin(0));
    for (i = 0; i < 20; ++i)
        check("fill", gsl_fill((int)(i * 10), 400, 8, 8, 2));
    check("submit", gsl_submit(GSL_WAIT));

    check("init keep", gsl_init(&k, keep_buf, sizeof keep_buf, GSL_KEEP));
    check("select keep", gsl_select(&k));
    check("begin keep", gsl_begin(0));
    for (i = 0; i < 10; ++i) {
        e = gsl_fill((int)(i * 10), 420, 8, 8, 3);
        if (e) {
            sayn("keep full", e);
            sayn("keep at", i);
            break;
        }
    }
    sayn("keep submit", gsl_submit(GSL_WAIT));
    sayn("keep count", k.count);
    check("select own", gsl_select(0));
    check("begin own", gsl_begin(0));
    check("wipe", gsl_fill(0, 420, 640, 8, 0));
    check("submit own", gsl_submit(GSL_WAIT));
    check("select again", gsl_select(&k));
    sayn("again", gsl_submit(GSL_WAIT));
    check("select back", gsl_select(0));
    wait_key("full");
    closed();
}

static void refusals(void)
{
    gss_surface *img, *four;

    start();
    sayn("no display", gsl_begin(0));
    screen();
    img = surface(8, 8, GS_I8);
    four = surface(16, 16, GS_I4);
    check("begin", gsl_begin(0));
    check("lock", gss_lock(img, 0));
    sayn("locked", gsl_copy(img, rect(0, 0, 8, 8), 0, 0));
    check("unlock", gss_unlock(img));
    sayn("flags", gsl_blit(img, rect(0, 0, 8, 8), 0, 0, 0x10, 0, 0, 0));
    sayn("first", gsl_submit(GSL_WAIT));        /* the locked copy's, kept */
    check("begin2", gsl_begin(0));
    check("fill1", gsl_fill(0, 0, 10, 10, 1));
    check("target", gsl_target(four));
    check("copy", gsl_copy(img, rect(0, 0, 8, 8), 0, 0));
    check("target back", gsl_target(0));
    check("fill2", gsl_fill(20, 0, 10, 10, 2));
    sayn("refused", gsl_submit(GSL_WAIT));
    check("begin3", gsl_begin(0));
    check("lock2", gss_lock(img, 0));
    sayn("queued", gsl_copy(img, rect(0, 0, 8, 8), 0, 0));
    check("unlock2", gss_unlock(img));
    check("fill3", gsl_fill(40, 0, 10, 10, 3));
    sayn("kept", gsl_submit(GSL_WAIT));
    wait_key("refusals");
    closed();
}

static char chars[301];

static void text(void)
{
    struct gsp_font f;
    gss_surface *s;
    unsigned i;

    start();
    screen();
    s = surface(2400, 16, GS_I8);
    sayn("surface", s->handle);
    f.len = sizeof f;
    check("font", gsp_font_open("OO Term", 8, 16, &f));
    sayn("font", f.handle);
    sayn("font width", f.width);
    sayn("font height", f.height);
    for (i = 0; i < 300; ++i)
        chars[i] = (char)(32 + i % 95);
    chars[300] = 0;
    check("begin", gsl_begin(s));
    check("text", gsl_text(0, 0, &f, 1, 2, 0, chars));
    sayn("commands", gsl_current()->count);
    check("submit", gsl_submit(GSL_WAIT));
    sayn("width", gsp_text_width(&f, chars));
    check("close", gsp_font_close(&f));
    wait_key("text");
    closed();
}

static uint8_t images[4][256];
static uint8_t small_image[32];

static void sprites(void)
{
    static const uint16_t frames[4] = { 0, 1, 2, 3 };
    struct gsp_anim a;
    gss_surface *img;
    unsigned k, x, y, step;

    start();
    screen();
    img = surface(256, 16, GS_I8);
    for (k = 0; k < 4; ++k)
        for (y = 0; y < 16; ++y)
            for (x = 0; x < 16; ++x)
                images[k][y * 16 + x] = (uint8_t)(1 + (x < 8 ? k : k + 1) % 4);
    for (k = 0; k < 32; ++k)
        small_image[k] = 0x33;
    check("bank0", gsp_bank(0, 0, 16, 16, 8, 4, &step));
    sayn("step", step);
    check("bank1", gsp_bank(1, 4, 8, 8, 4, 1, 0));
    check("images", gsp_images(img, 0));
    check("load0", gsp_load(0, 0, 4, images));
    check("load1", gsp_load(1, 0, 1, small_image));
    check("set0", gsp_set(0, 0, 0, 50, 40, GSP_FRONT));
    check("set1", gsp_set(1, 1, 0, 100, 40, GSP_FRONT));
    check("flip", gsp_flip());
    wait_key("sprites");
    check("attr", gsp_attr(0, GSP_FRONT | GSP_HFLIP));
    check("flip", gsp_flip());
    wait_key("flipped");
    a.len = sizeof a;
    a.images = frames;
    a.count = 4;
    a.ticks = 2;
    a.flags = 0;
    check("play", gsp_play(0, &a));
    check("animate", gsp_animate(5));
    sayn("playing", gsp_playing(0));
    check("flip", gsp_flip());
    wait_key("animated");
    check("animate", gsp_animate(10));
    sayn("playing", gsp_playing(0));
    check("flip", gsp_flip());
    wait_key("ended");
    check("move", gsp_move(0, -8, 40));
    check("flip", gsp_flip());
    wait_key("edge");
    check("hide", gsp_hide_all());
    check("flip", gsp_flip());
    wait_key("hidden");
    closed();
}

static uint8_t tile_pixels[4 * 64];
#define WORLD_W 100u
#define WORLD_H 150u
static uint16_t world[WORLD_W * WORLD_H];

static void view(struct gsp_tilemap *t, unsigned x, unsigned y)
{
    check("view", gsp_view(t, x, y));
    line_start("view ");
    putn(x);
    putc_(' ');
    putn(y);
    puts_("\r\n");
    oodos_call(CON_IN_, 0);
}

static void tiles(void)
{
    struct gsp_tilemap t;
    gss_surface *ts;
    unsigned i, c, r;

    start();
    screen();
    for (i = 0; i < sizeof tile_pixels; ++i)
        tile_pixels[i] = (uint8_t)(i / 64u);
    ts = surface(8, 32, GS_I8);
    check("upload", gst_upload(ts, rect(0, 0, 8, 32), tile_pixels, 0));
    t.len = sizeof t;
    check("tiles", gsp_tiles(&t, 1, ts, GSP_T8BPP | GSP_MAPW64 | GSP_MAPH64));
    check("put", gsp_tile_put(&t, 0, 0, GSP_TILE(2)));
    wait_key("tile put");
    for (r = 0; r < WORLD_H; ++r)
        for (c = 0; c < WORLD_W; ++c)
            world[r * WORLD_W + c] = GSP_TILE(1 + (c + 2 * r) % 3);
    check("world", gsp_world(&t, world, WORLD_W, WORLD_H));
    view(&t, 0, 0);
    view(&t, 12, 0);
    view(&t, 300, 100);
    view(&t, 40, 20);
    view(&t, 700, 150);         /* a jump, past the world's right edge */
    view(&t, 40, 500);          /* a jump down */
    view(&t, 40, 540);          /* steps down, the map's rows wrapping past its 64th */
    view(&t, 40, 620);
    view(&t, 40, 520);          /* and back up */
    view(&t, 64, 560);          /* a diagonal step */
    view(&t, 700, 960);         /* the world's bottom right, past both edges */
    check("free", gsp_tiles_free(&t));
    closed();
}

/* Records reused, lens, a second tile layer, and gs_shutdown and gs_init: G2 forgets what it held. */
static void stale(void)
{
    struct {
        struct gsl_list l;
        uint8_t more[8];
    } big;
    struct gsl_list l;
    struct gsp_font f;
    struct gsp_anim a;
    struct gsp_tilemap t, t0, t2;
    gss_surface *s, *s2, *ts, *img;
    static const uint16_t one[1] = { 0 };

    start();
    screen();
    s = surface(16, 16, GS_I8);
    check("begin", gsl_begin(s));
    check("free", gss_free(s));
    s2 = surface(16, 16, GS_I8);
    sayn("same record", s2 == s);
    sayn("stale target", gsl_fill(0, 0, 4, 4, 1));
    check("free2", gss_free(s2));

    big.l.len = sizeof big;
    sayn("long len", gsl_init(&big.l, small_buf, sizeof small_buf, 0));
    sayn("long filled", big.l.len);
    sayn("list size", sizeof(struct gsl_list));
    l.len = sizeof l - 2u;
    sayn("short len", gsl_init(&l, small_buf, sizeof small_buf, 0));
    l.len = sizeof l;
    sayn("too small", gsl_init(&l, small_buf, GSL_MIN - 1u, 0));
    f.len = 0;
    sayn("font len", gsp_font_open("OO Term", 8, 16, &f));
    f.len = sizeof f;
    sayn("font cell", gsp_font_open("OO Term", 9, 16, &f));
    check("bank", gsp_bank(0, 0, 8, 8, 8, 1, 0));
    a.len = 0;
    a.images = one;
    a.count = 1;
    a.ticks = 1;
    a.flags = 0;
    sayn("anim len", gsp_play(0, &a));

    ts = surface(8, 32, GS_I8);
    t.len = sizeof t;
    check("tiles", gsp_tiles(&t, 1, ts, GSP_T8BPP | GSP_MAPW64 | GSP_MAPH64));
    sayn("tiles again", gsp_tiles(&t, 1, ts, GSP_T8BPP | GSP_MAPW64 | GSP_MAPH64));
    t0.len = sizeof t0;
    sayn("layer 0", gsp_tiles(&t0, 0, ts, GSP_T8BPP));
    t2.len = sizeof t2;
    check("tiles2", gsp_tiles(&t2, 1, ts, GSP_T8BPP));
    sayn("replaced", gsp_tile_put(&t, 0, 0, GSP_TILE(1)));
    sayn("new", gsp_tile_put(&t2, 0, 0, GSP_TILE(1)));

    img = surface(256, 1, GS_I8);
    check("images", gsp_images(img, 0));
    check("shutdown", gs_shutdown());
    start();
    screen();
    sayn("after fill", gsl_fill(0, 0, 1, 1, 1));
    sayn("after load", gsp_load(0, 0, 1, small_image));
    sayn("after tiles", gsp_tile_put(&t2, 0, 0, GSP_TILE(1)));
    wait_key("stale");
    closed();
}

/* A surface locked after a list names it: the submit sends nothing. */
static void late(void)
{
    gss_surface *img;

    start();
    screen();
    img = surface(8, 8, GS_I8);
    check("begin", gsl_begin(0));
    check("fill", gsl_fill(0, 0, 10, 10, 1));
    check("target", gsl_target(img));
    check("fill img", gsl_fill(0, 0, 8, 8, 2));
    check("target back", gsl_target(0));
    check("lock", gss_lock(img, 0));
    sayn("late", gsl_submit(GSL_WAIT));
    check("unlock", gss_unlock(img));
    check("begin2", gsl_begin(0));
    check("fill2", gsl_fill(20, 0, 10, 10, 2));
    sayn("after", gsl_submit(GSL_WAIT));
    wait_key("late");
    closed();
}

/* The sprites after the display is given back and taken again. */
static void reopen(void)
{
    gss_surface *img;
    unsigned k;

    start();
    screen();
    img = surface(256, 16, GS_I8);
    for (k = 0; k < 256; ++k)
        images[0][k] = 3;
    check("bank", gsp_bank(0, 0, 16, 16, 8, 1, 0));
    check("images", gsp_images(img, 0));
    check("load", gsp_load(0, 0, 1, images));
    check("set", gsp_set(0, 0, 0, 50, 40, GSP_FRONT));
    check("flip", gsp_flip());
    wait_key("shown");
    check("close", gsd_close());
    screen();
    sayn("load closed", gsp_load(0, 0, 1, images));
    check("images again", gsp_images(img, 0));
    check("flip again", gsp_flip());
    wait_key("again");
    closed();
}

/* A list of GSL_MIN bytes: text cut to fit, a blit, all drawn. */
static uint8_t min_buf[GSL_MIN];

static void small(void)
{
    struct gsl_list l;
    gss_surface *mono;

    start();
    screen();
    mono = surface(16, 8, GS_I1);
    check("upload1", gst_upload(mono, rect(0, 0, 16, 8), ones, 0));
    l.len = sizeof l;
    check("init", gsl_init(&l, min_buf, sizeof min_buf, 0));
    check("select", gsl_select(&l));
    check("begin", gsl_begin(0));
    check("text", gsl_text(10, 10, 0, 2, 3, 0, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcd"));
    check("expand", gsl_blit(mono, rect(0, 0, 16, 8), 10, 40, GSL_EXPAND, 0, 2, 3));
    check("submit", gsl_submit(GSL_WAIT));
    check("select own", gsl_select(0));
    wait_key("small");
    closed();
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "list"))
        list();
    else if (same(w, "blit"))
        blit();
    else if (same(w, "full"))
        full();
    else if (same(w, "refusals"))
        refusals();
    else if (same(w, "text"))
        text();
    else if (same(w, "sprites"))
        sprites();
    else if (same(w, "tiles"))
        tiles();
    else if (same(w, "stale"))
        stale();
    else if (same(w, "late"))
        late();
    else if (same(w, "reopen"))
        reopen();
    else if (same(w, "small"))
        small();
    else
        say("what?");
    return 0;
}
