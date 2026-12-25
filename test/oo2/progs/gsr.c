/* gsr.c: G5a's test program, GSR.816, linked with oogs.lib and run from the shell by test/oo2/test_render.cpp with a
 * word saying what to do: scaled columns drawn by gsr_cols into a surface through the aperture and into a frame in
 * memory, gsr_cols's refusals, and the measurement. Each step says "gsr: <what>" on the console and, where the test
 * reads the frame, waits for a key after saying it. Numbers are said in decimal.
 *
 *   GSR scenes SEED  320 x 200 I8 frame buffers (a GSS_BANK back buffer: kit oo2/0.15), a frame of 64 KB in memory
 *                    at a bank's start, and a texture of 16 KB; then each of gsr_scene.h's scenes (5 fixed, 8 seeded
 *                    from SEED): the target cleared to 0, the texture filled for the scene's texh, a set opened for
 *                    its view, its posts drawn by one gsr_cols; "drawn K E" (gsr_cols's result), "heights K N" and
 *                    "code K B" (gsr_info's), and "scene K" and a key; the set and the texture closed. First "ram A"
 *                    (the frame's address), "surface H" (the back buffer's handle) and "surface bytes N" (its size:
 *                    a 200-row frame buffer is made the layer's 240 rows)
 *   GSR gen          the library's maker of scalers, in assembly (gs__gsr_emit, what gsr_cols uses), against its
 *                    statement in C (gs__gsr_gen, the one the host check runs in its model of the 65816): every even
 *                    height to 512 at five shapes of view, pitch and texh, byte for byte; "gen made N" (the scalers
 *                    compared), "gen bytes N" (their bytes in all) and "gen differ N" (the scalers not the same)
 *   GSR errors       the refusals and the edges, each said by name (test_render.cpp lists them), then "closed"
 *   GSR bench        the measurement: posts drawn again and again, each "gsr: time WHAT reps R cols C ms M", and the
 *                    scalers made for every height, "gsr: make ..." (gsr_info's figures and the milliseconds)
 *
 * No printf: numbers by hand.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs.h>
#include <oodos.h>

#include "gsr_scene.h"
#include "../../../src/gsr_gen.h"  /* (GS's own, private: the maker's two forms, compared by "GSR gen") */

#define OS_EXIT_   0x0001u
#define CON_OUT_   0x0100u
#define CON_IN_    0x0101u
#define K64        65536ul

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
    puts_("gsr: ");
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

/* "gsr: WHAT K N" */
static void saykn(const char *what, unsigned k, unsigned long n)
{
    line_start(what);
    putc_(' ');
    putn(k);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

static void wait_key(void)
{
    oodos_call(CON_IN_, 0);
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static unsigned long number(const char *s)
{
    unsigned long n = 0;

    while (*s >= '0' && *s <= '9')
        n = n * 10u + (unsigned)(*s++ - '0');
    return n;
}

static void check(const char *what, unsigned e)
{
    if (e) {
        sayn(what, e);
        gs_shutdown();
        oodos_call(OS_EXIT_, 1);
    }
}

static void start(void)
{
    check("init", gs_init(GS_VERSION, 0));
    check("mode", gsd_mode(640, 480));
    check("buffers", gsd_buffers(2, 320, 200, GS_I8));
}

static void closed(void)
{
    check("shutdown", gs_shutdown());
    say("closed");
}

/* `pages` of memory (MEM_ALLOC) with `flags`: its address, or 0 with *e the error. */
static uint32_t mem_alloc(unsigned pages, unsigned flags, unsigned *e)
{
    struct oodos_mem_alloc b;

    b.len = sizeof b;
    b.flags = flags;
    b.pages = pages;
    b.bank = 0;
    *e = oodos_callp(MEM_ALLOC, &b);
    return *e ? 0 : (uint32_t)oodos_x << 16 | oodos_a;
}

static uint32_t mem_or_stop(unsigned pages, unsigned flags)
{
    unsigned e;
    uint32_t m = mem_alloc(pages, flags, &e);

    check("memory", e);
    return m;
}

static unsigned long mem_free_pages(void)
{
    struct oodos_mem_info mi;

    mi.len = sizeof mi;
    check("info", oodos_callp(MEM_INFO, &mi));
    return mi.free;
}

#define BYTE(a) (*(uint8_t *)(a))

static void clear_mem(uint32_t m, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; ++i)
        BYTE(m + i) = 0;
}

static void clear_surface(gss_surface *s)
{
    void *at;

    check("lock", gss_lock(s, &at));
    clear_mem((uint32_t)at, s->bytes);
    check("unlock", gss_unlock(s));
}

static void fill_texture(uint32_t tex, unsigned texh)
{
    unsigned c, t, ncols = SC_TEXBYTES / texh;
    uint32_t at = tex;

    for (c = 0; c < ncols; ++c)
        for (t = 0; t < texh; ++t)
            BYTE(at++) = sc_texel((uint16_t)t, (uint16_t)c);
}

static struct gsr_col posts[SC_MAXPOSTS];

static void view_of(struct gsr_view *v, const struct sc_view *sv, gss_surface *surf, uint32_t ram)
{
    v->len = sizeof *v;
    v->surf = sv->ram ? 0 : surf;
    v->mem = sv->ram ? (void *)(ram + (sv->skip ? SC_RAMSKIP : 0u)) : 0;
    v->pitch = sv->ram ? sv->pitch : 0;
    v->x0 = sv->x0;
    v->y0 = sv->y0;
    v->width = sv->width;
    v->height = sv->height;
    v->hmax = sv->hmax;
    v->texh = sv->texh;
}

/* ---- the scenes ---------------------------------------------------------------------------------------------- */

static void scenes(uint32_t seed)
{
    struct gsr_view v;
    struct gsr_info in;
    gss_surface *surf;
    gsr_set *set;
    gsr_tex *tex;
    uint32_t ram, texm;
    unsigned k, n;

    start();
    surf = gsd_back();
    ram = mem_or_stop(256, MAF_BANK);
    texm = mem_or_stop(SC_TEXBYTES / 256u, 0);
    sayn("ram", ram);
    sayn("surface", surf->handle);
    sayn("surface bytes", surf->bytes);
    for (k = 0; k < SC_COUNT; ++k) {
        const struct sc_view *sv = &sc_views[k];

        if (sv->ram)
            clear_mem(ram, K64);
        else
            clear_surface(surf);
        fill_texture(texm, sv->texh);
        check("tex", gsr_tex_open((void *)texm, SC_TEXBYTES, &tex));
        view_of(&v, sv, surf, ram);
        check("open", gsr_open(&v, &set));
        n = sc_posts((uint16_t)k, seed, posts);
        saykn("drawn", k, gsr_cols(set, tex, posts, n));
        in.len = sizeof in;
        check("info", gsr_info(set, &in));
        saykn("heights", k, in.heights);
        saykn("code", k, in.code);
        sayn("scene", k);
        wait_key();
        check("close", gsr_close(set));
        check("tex close", gsr_tex_close(tex));
    }
    closed();
}

/* ---- the maker's two forms -------------------------------------------------------------------------------------- */

static void gen(void)
{
    static const uint16_t shapes[5][3] = {          /* vh, pitch, texh */
        { 200, 320, 64 }, { 151, 336, 48 }, { 120, 16, 128 }, { 64, 320, 1 }, { 2, 320, 255 }
    };
    static uint8_t a[4096], b[4096];
    struct gs__gsr_gen g;
    unsigned i, h, la, lb, k, made = 0, differ = 0;
    uint32_t bytes = 0;

    for (i = 0; i < 5; ++i)
        for (h = 2; h <= 512; h += 2) {
            for (k = 0; k < sizeof a; ++k)
                a[k] = b[k] = 0xEA;
            gs__gsr_start(&g, shapes[i][1], shapes[i][0], shapes[i][2], h);
            la = gs__gsr_emit(a, &g);
            lb = gs__gsr_gen(b, shapes[i][1], shapes[i][0], shapes[i][2], h);
            for (k = 0; k < la + 1u && k < sizeof a; ++k)   /* the byte past it too: nothing written there */
                if (a[k] != b[k])
                    break;
            differ += la != lb || k != la + 1u;
            bytes += la;
            ++made;
        }
    sayn("gen made", made);
    sayn("gen bytes", bytes);
    sayn("gen differ", differ);
    say("closed");
}

/* ---- the refusals and the edges -------------------------------------------------------------------------------- */

static void one_post(struct gsr_col *p, int x, unsigned w, unsigned h, uint32_t tex)
{
    p->x = (int16_t)x;
    p->w = (uint16_t)w;
    p->h = (uint16_t)h;
    p->tex = tex;
}

static void errors(void)
{
    struct gsr_view v, good;
    struct gsr_info in;
    struct gs_caps caps;
    gss_surface *surf, *plain, *banked;
    gsr_set *set, *s2, *many[9];
    gsr_tex *tex, *t2;
    uint32_t ram, texm, before;
    unsigned i, e;

    caps.len = sizeof caps;
    check("init", gs_init(GS_VERSION, &caps));
    sayn("caps len", caps.len);
    sayn("caps sizeof", sizeof caps);
    sayn("flags2", caps.flags2);
    sayn("features2", caps.vid_features2);
    sayn("ap fw", caps.ap_fw);
    check("shutdown", gs_shutdown());
    start();
    surf = gsd_back();
    ram = mem_or_stop(256, MAF_BANK);
    texm = mem_or_stop(SC_TEXBYTES / 256u, 0);
    fill_texture(texm, 64);
    clear_mem(ram, K64);

    good.len = sizeof good;
    good.surf = 0;
    good.mem = (void *)ram;
    good.pitch = 320;
    good.x0 = good.y0 = 0;
    good.width = 320;
    good.height = 200;
    good.hmax = 512;
    good.texh = 64;

    /* gsr_open's refusals */
    v = good;
    v.len = sizeof v - 2u;
    sayn("short len", gsr_open(&v, &set));
    v = good;
    v.surf = surf;
    sayn("both targets", gsr_open(&v, &set));
    v = good;
    v.mem = 0;
    sayn("no target", gsr_open(&v, &set));
    v = good;
    v.mem = (void *)(ram + K64 - 1000u);
    sayn("crosses a bank", gsr_open(&v, &set));
    v = good;
    v.pitch = 300;
    sayn("pitch short", gsr_open(&v, &set));
    v = good;
    v.hmax = 201;
    sayn("hmax odd", gsr_open(&v, &set));
    v.hmax = 514;
    sayn("hmax over", gsr_open(&v, &set));
    v.hmax = 0;
    sayn("hmax 0", gsr_open(&v, &set));
    v = good;
    v.texh = 0;
    sayn("texh 0", gsr_open(&v, &set));
    v.texh = 257;
    sayn("texh over", gsr_open(&v, &set));
    v = good;
    v.width = 0;
    sayn("width 0", gsr_open(&v, &set));
    v = good;
    v.mem = 0;
    v.surf = surf;
    v.pitch = 0;
    v.y0 = (uint16_t)(surf->height - v.height + 1u);
    sayn("outside surface", gsr_open(&v, &set));
    check("plain", gss_alloc(320, 200, GS_I8, GSS_CLEAR, &plain));
    v.y0 = 0;
    v.surf = plain;
    sayn("not bank", gsr_open(&v, &set));
    v.surf = surf;
    v.pitch = 336;
    sayn("surface pitch", gsr_open(&v, &set));

    /* textures */
    sayn("tex 0 bytes", gsr_tex_open((void *)texm, 0, &tex));
    sayn("tex over", gsr_tex_open((void *)ram, K64 + 1u, &tex));
    sayn("tex crosses", gsr_tex_open((void *)(ram + 256u), K64, &tex));
    sayn("tex null", gsr_tex_open(0, 256, &tex));
    check("tex", gsr_tex_open((void *)texm, SC_TEXBYTES, &tex));

    /* gsr_cols on a frame in memory: n 0, no posts, a texture column past the texture (the posts before it drawn,
     * none after), a texture column's high word set */
    check("open", gsr_open(&good, &set));
    sayn("n 0", gsr_cols(set, tex, 0, 0));
    sayn("posts 0", gsr_cols(set, tex, 0, 3));
    one_post(&posts[0], 0, 1, 100, 0);
    one_post(&posts[1], 1, 1, 100, SC_TEXBYTES - 64u + 1u);
    one_post(&posts[2], 2, 1, 100, 64);
    sayn("tex past", gsr_cols(set, tex, posts, 3));
    sayn("before drawn", BYTE(ram + 100ul * 320u + 0u));
    sayn("after drawn", BYTE(ram + 100ul * 320u + 2u));
    one_post(&posts[0], 5, 1, 100, SC_TEXBYTES - 64u);
    sayn("tex last", gsr_cols(set, tex, posts, 1));
    sayn("last drawn", BYTE(ram + 100ul * 320u + 5u) == sc_texel(32, SC_TEXBYTES / 64u - 1u));
    one_post(&posts[0], 6, 1, 100, 0x10000ul);
    sayn("tex high", gsr_cols(set, tex, posts, 1));
    sayn("wrong set", gsr_cols((gsr_set *)tex, tex, posts, 1));
    sayn("wrong tex", gsr_cols(set, (gsr_tex *)set, posts, 1));

    /* the path: GSR_CARD has no card yet; a value past it */
    sayn("path card", gsr_path(GSR_CARD));
    sayn("path 3", gsr_path(3));
    sayn("path soft", gsr_path(GSR_SOFT));
    one_post(&posts[0], 10, 1, 100, 0);
    sayn("soft", gsr_cols(set, tex, posts, 1));
    sayn("path auto", gsr_path(GSR_AUTO));

    /* a set closed, and its memory given back: OODOS's free pages as they were before it */
    in.len = sizeof in;
    check("info", gsr_info(set, &in));
    sayn("heights made", in.heights);
    check("close", gsr_close(set));
    sayn("closed set", gsr_cols(set, tex, posts, 1));
    sayn("close again", gsr_close(set));
    sayn("info closed", gsr_info(set, &in));
    before = mem_free_pages();
    check("open", gsr_open(&good, &set));
    for (i = 0; i < 40; ++i)
        one_post(&posts[i], (int)i, 1, 2u + 12u * i, 0);
    check("draw", gsr_cols(set, tex, posts, 40));
    check("info", gsr_info(set, &in));
    sayn("blocks", in.blocks);
    sayn("held", mem_free_pages() < before);
    check("close", gsr_close(set));
    sayn("given back", mem_free_pages() == before);

    /* 8 sets at most */
    for (i = 0, e = 0; i < 9 && !e; ++i)
        e = gsr_open(&good, &many[i]);
    sayn("sets", i - (e != 0));
    sayn("ninth", e);
    for (i = 0; i < 8; ++i)
        check("close", gsr_close(many[i]));

    /* a surface target: its surface freed since (GS_E_STATE), and with no display held (gss_lock's) */
    check("banked", gss_alloc(320, 200, GS_I8, GSS_CLEAR | GSS_BANK, &banked));
    v = good;
    v.mem = 0;
    v.pitch = 0;
    v.surf = banked;
    check("open banked", gsr_open(&v, &s2));
    one_post(&posts[0], 0, 4, 100, 0);
    sayn("banked", gsr_cols(s2, tex, posts, 1));
    sayn("banked locks", banked->locks);
    check("gsd close", gsd_close());
    sayn("no display", gsr_cols(s2, tex, posts, 1));
    check("mode", gsd_mode(640, 480));
    sayn("display again", gsr_cols(s2, tex, posts, 1));
    check("free", gss_free(banked));
    sayn("surface freed", gsr_cols(s2, tex, posts, 1));
    check("close", gsr_close(s2));

    /* textures closed; gs_shutdown closes what is open and gives the memory back */
    check("open", gsr_open(&good, &s2));
    check("tex close", gsr_tex_close(tex));
    sayn("tex closed", gsr_cols(s2, tex, posts, 1));
    check("close", gsr_close(s2));
    sayn("tex close again", gsr_tex_close(tex));
    before = mem_free_pages();
    check("tex", gsr_tex_open((void *)texm, SC_TEXBYTES, &t2));
    check("open", gsr_open(&good, &set));
    check("draw", gsr_cols(set, t2, posts, 1));
    sayn("open at shutdown", mem_free_pages() < before);
    check("shutdown", gs_shutdown());
    sayn("shutdown gave back", mem_free_pages() == before);
    check("init", gs_init(GS_VERSION, 0));
    sayn("set after shutdown", gsr_close(set));
    sayn("tex after shutdown", gsr_tex_close(t2));
    closed();
}

/* ---- the measurement ------------------------------------------------------------------------------------------ */

#define REPS 10u

static void say_time(const char *what, unsigned reps, unsigned cols, uint32_t ms)
{
    line_start("time ");
    puts_(what);
    puts_(" reps ");
    putn(reps);
    puts_(" cols ");
    putn(cols);
    puts_(" ms ");
    putn(ms);
    puts_("\r\n");
}

/* n posts of width w from x 0, height h, the texture's columns in turn. */
static unsigned row_of(unsigned n, unsigned w, unsigned h)
{
    unsigned i;

    for (i = 0; i < n; ++i)
        one_post(&posts[i], (int)(i * w), w, h, (uint32_t)(i % 256u) * 64u);
    return n;
}

static void timed(const char *what, gsr_set *set, gsr_tex *tex, unsigned n, unsigned w, unsigned h)
{
    uint32_t t;
    unsigned k;

    row_of(n, w, h);
    check("warm", gsr_cols(set, tex, posts, n));    /* the scaler made */
    t = gsi_ms();
    for (k = 0; k < REPS; ++k)
        check("draw", gsr_cols(set, tex, posts, n));
    say_time(what, REPS, n * w, gsi_ms() - t);
}

static void say_make(const char *what, gsr_set *set, uint32_t ms)
{
    struct gsr_info in;

    in.len = sizeof in;
    check("info", gsr_info(set, &in));
    line_start("make ");
    puts_(what);
    puts_(" heights ");
    putn(in.heights);
    puts_(" code ");
    putn(in.code);
    puts_(" memory ");
    putn(in.memory);
    puts_(" blocks ");
    putn(in.blocks);
    puts_(" ms ");
    putn(ms);
    puts_("\r\n");
}

/* Every even height from 2 to hmax made, one gsr_cols each, timed. */
static void make_all(const char *what, struct gsr_view *v, gsr_tex *tex)
{
    gsr_set *set;
    uint32_t t;
    unsigned h;

    check("open", gsr_open(v, &set));
    t = gsi_ms();
    for (h = 2; h <= v->hmax; h += 2) {
        one_post(&posts[0], 0, 1, h, 0);
        check("make", gsr_cols(set, tex, posts, 1));
    }
    say_make(what, set, gsi_ms() - t);
    check("close", gsr_close(set));
}

static void bench(void)
{
    static const unsigned heights[6] = { 8, 24, 64, 128, 200, 400 };
    static const char *const names[6] = { "h8", "h24", "h64", "h128", "h200", "h400" };
    struct gsr_view v;
    gss_surface *surf;
    gsr_set *aset, *rset;
    gsr_tex *tex;
    uint32_t ram, texm, t;
    unsigned i, k;
    struct gs_rect r;

    start();
    surf = gsd_back();
    ram = mem_or_stop(256, MAF_BANK);
    texm = mem_or_stop(SC_TEXBYTES / 256u, 0);
    fill_texture(texm, 64);
    check("tex", gsr_tex_open((void *)texm, SC_TEXBYTES, &tex));
    v.len = sizeof v;
    v.surf = surf;
    v.mem = 0;
    v.pitch = 0;
    v.x0 = v.y0 = 0;
    v.width = 320;
    v.height = 200;
    v.hmax = 512;
    v.texh = 64;
    check("open", gsr_open(&v, &aset));
    check("lock", gss_lock(surf, 0));       /* held across the frames, as a game would */
    for (i = 0; i < 6; ++i)
        timed(names[i], aset, tex, 320, 1, heights[i]);
    timed("h128 w2", aset, tex, 160, 2, 128);
    timed("h128 w4", aset, tex, 80, 4, 128);
    check("unlock", gss_unlock(surf));
    timed("h128 unlocked", aset, tex, 320, 1, 128);     /* each gsr_cols locks and unlocks (VID_MAP) */
    check("close", gsr_close(aset));

    v.surf = 0;
    v.mem = (void *)ram;
    v.pitch = 320;
    check("open", gsr_open(&v, &rset));
    timed("ram h128", rset, tex, 320, 1, 128);
    timed("ram h400", rset, tex, 320, 1, 400);
    /* a frame in memory, then sent to the surface by DMA (gst_upload) */
    row_of(320, 1, 128);
    r.x = r.y = 0;
    r.w = 320;
    r.h = 200;
    t = gsi_ms();
    for (k = 0; k < REPS; ++k) {
        check("draw", gsr_cols(rset, tex, posts, 320));
        check("upload", gst_upload(surf, &r, (void *)ram, 320));
    }
    say_time("ram h128 upload", REPS, 320, gsi_ms() - t);
    t = gsi_ms();
    for (k = 0; k < REPS; ++k)
        check("upload", gst_upload(surf, &r, (void *)ram, 320));
    say_time("upload alone", REPS, 0, gsi_ms() - t);
    check("close", gsr_close(rset));

    /* the scalers made, every even height to hmax, at the largest view (320 x 200) and others */
    make_all("v200 t64", &v, tex);
    v.texh = 128;
    make_all("v200 t128", &v, tex);
    v.texh = 32;
    make_all("v200 t32", &v, tex);
    v.texh = 64;
    v.height = 120;
    make_all("v120 t64", &v, tex);
    closed();
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "scenes"))
        scenes(argc > 2 ? number(argv[2]) : 1u);
    else if (same(w, "gen"))
        gen();
    else if (same(w, "errors"))
        errors();
    else if (same(w, "bench"))
        bench();
    else
        say("what?");
    return 0;
}
