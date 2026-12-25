/* gsr.c: G5a's test program, GSR.816, linked with oogs.lib and run from the shell by test/oo2/test_render.cpp with a
 * word saying what to do: scaled columns drawn by gsr_cols into a surface through the aperture and into a frame in
 * memory, gsr_cols's refusals, and the measurement. Each step says "gsr: <what>" on the console and, where the test
 * reads the frame, waits for a key after saying it. Numbers are said in decimal.
 *
 *   GSR scenes SEED  320 x 200 I8 frame buffers (a GSS_BANK back buffer: kit oo2/0.15), a frame of 64 KB in memory
 *                    at a bank's start, a texture of 16 KB and one of 80 KB from a bank's start; then each of
 *                    gsr_scene.h's scenes (11 fixed, 8 seeded from SEED): the target cleared to 0, the texture filled
 *                    for the scene's texh, a set opened for its view (two for a scene in strips), its posts drawn by
 *                    one gsr_cols; "drawn K E" (gsr_cols's result), "heights K N", "code K B" and "posts K P"
 *                    (gsr_info's), and "scene K" and a key; the sets and the texture closed. A scene drawn with
 *                    memory run out says first "nomem K E" and "nomem posts K P" (that gsr_cols's result and
 *                    gsr_info's posts), its memory then given back. First "ram A" (the frame's address), "big A"
 *                    (the big texture's), "surface H" (the back buffer's handle) and "surface bytes N" (its size:
 *                    a 200-row frame buffer is made the layer's 240 rows)
 *   GSR gen          the library's maker of scalers, in assembly (gs__gsr_emit, what gsr_cols uses), against its
 *                    statement in C (gs__gsr_gen, the one the host check runs in its model of the 65816): every even
 *                    height to 512 at eight shapes of view, pitch, texh and placement, byte for byte; "gen made N" (the
 *                    scalers compared), "gen bytes N" (their bytes in all) and "gen differ N" (the scalers not the
 *                    same)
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

#include "gsr_rscene.h"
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

static void fill_texture(uint32_t tex, unsigned texh, uint32_t bytes)
{
    unsigned c, t, ncols = (unsigned)(bytes / texh);
    uint32_t at = tex;

    for (c = 0; c < ncols; ++c)
        for (t = 0; t < texh; ++t)
            BYTE(at++) = sc_texel((uint16_t)t, (uint16_t)c);
}

static struct gsr_col posts[SC_MAXPOSTS];
static struct gsr_run runl[RS_MAXRUNS];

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
    v->rule = sv->rule;
    v->row0 = sv->row0;
}

/* OODOS's memory all taken, in blocks as large as it will give: their count, the addresses in hogs. */
#define NHOGS 400u
static uint32_t hogs[NHOGS];

static unsigned hog(void)
{
    static const unsigned sizes[4] = { 4096, 256, 16, 1 };
    unsigned i, n = 0, e;
    uint32_t m;

    for (i = 0; i < 4; ++i)
        for (;;) {
            m = mem_alloc(sizes[i], MAF_CROSS, &e);
            if (e)
                break;
            if (n == NHOGS)
                check("hogs", 1);
            hogs[n++] = m;
        }
    return n;
}

static void unhog(unsigned n)
{
    while (n)
        check("unhog", oodos_call(MEM_FREE, hogs[--n]));
}

/* ---- the scenes ---------------------------------------------------------------------------------------------- */

static void clear_target(const struct sc_view *sv, gss_surface *surf, uint32_t ram)
{
    if (sv->ram)
        clear_mem(ram, K64);
    else
        clear_surface(surf);
}

static void scenes(uint32_t seed)
{
    struct gsr_view v;
    struct gsr_info in;
    gss_surface *surf;
    gsr_set *set, *set2;
    gsr_tex *tex;
    uint32_t ram, texm, bigm, tm;
    unsigned k, n, e, nh;

    start();
    surf = gsd_back();
    ram = mem_or_stop(256, MAF_BANK);
    texm = mem_or_stop(SC_TEXBYTES / 256u, 0);
    bigm = mem_or_stop((unsigned)(SC_BIGBYTES / 256u), MAF_BANK | MAF_CROSS);
    sayn("ram", ram);
    sayn("big", bigm);
    sayn("surface", surf->handle);
    sayn("surface bytes", surf->bytes);
    for (k = 0; k < SC_COUNT; ++k) {
        const struct sc_view *sv = &sc_views[k];

        clear_target(sv, surf, ram);
        tm = sv->big ? bigm : texm;
        fill_texture(tm, sv->texh, sc_texbytes(sv));
        check("tex", gsr_tex_open((void *)tm, sc_texbytes(sv), &tex));
        view_of(&v, sv, surf, ram);
        set2 = 0;
        if (sv->split) {            /* the top strip, and the rest: each placed in the whole view */
            v.rule = sv->height;
            v.height = sv->split;
            check("open", gsr_open(&v, &set));
            v.y0 = (uint16_t)(sv->y0 + sv->split);
            v.height = (uint16_t)(sv->height - sv->split);
            v.row0 = sv->split;
            check("open", gsr_open(&v, &set2));
        } else {
            check("open", gsr_open(&v, &set));
        }
        n = sc_posts((uint16_t)k, seed, posts);
        if (sv->hog) {              /* memory run out: no scaler made, nothing drawn; then given back */
            nh = hog();
            e = gsr_cols(set, tex, posts, n);
            in.len = sizeof in;
            check("info", gsr_info(set, &in));
            unhog(nh);
            saykn("nomem", k, e);
            saykn("nomem posts", k, in.posts);
            clear_target(sv, surf, ram);
        }
        e = gsr_cols(set, tex, posts, n);
        if (set2 && !e)
            e = gsr_cols(set2, tex, posts, n);
        saykn("drawn", k, e);
        in.len = sizeof in;
        check("info", gsr_info(set2 ? set2 : set, &in));
        saykn("heights", k, in.heights);
        saykn("code", k, in.code);
        saykn("posts", k, in.posts);
        sayn("scene", k);
        wait_key();
        check("close", gsr_close(set));
        if (set2)
            check("close", gsr_close(set2));
        check("tex close", gsr_tex_close(tex));
    }
    closed();
}

/* ---- the run scenes --------------------------------------------------------------------------------------------- */

static void runscenes(uint32_t seed)
{
    struct gsr_view v;
    struct gsr_info in;
    gss_surface *surf;
    gsr_set *set;
    gsr_tex *tex;
    uint32_t ram, texm, bigm, tm;
    unsigned k, n, e;

    start();
    surf = gsd_back();
    ram = mem_or_stop(256, MAF_BANK);
    texm = mem_or_stop(SC_TEXBYTES / 256u, 0);
    bigm = mem_or_stop((unsigned)(SC_BIGBYTES / 256u), MAF_BANK | MAF_CROSS);
    sayn("ram", ram);
    sayn("big", bigm);
    sayn("surface", surf->handle);
    sayn("surface bytes", surf->bytes);
    for (k = 0; k < RS_COUNT; ++k) {
        const struct sc_view *sv = &rs_views[k];

        clear_target(sv, surf, ram);
        tm = sv->big ? bigm : texm;
        fill_texture(tm, sv->texh, sc_texbytes(sv));
        check("tex", gsr_tex_open((void *)tm, sc_texbytes(sv), &tex));
        view_of(&v, sv, surf, ram);
        check("open", gsr_open(&v, &set));
        n = rs_runs((uint16_t)k, seed, runl);
        e = gsr_runs(set, tex, runl, n);
        saykn("runs drawn", k, e);
        in.len = sizeof in;
        check("info", gsr_info(set, &in));
        saykn("runs posts", k, in.posts);
        saykn("runs tables", k, in.tables);
        if (k == 0)                 /* walls after, by the same scalers: every patched RTL put back */
            saykn("walls", k, gsr_cols(set, tex, posts, rs_walls(posts, sv->texh,
                                                                   (uint16_t)(sc_texbytes(sv) / sv->texh))));
        sayn("run scene", k);
        wait_key();
        check("close", gsr_close(set));
        check("tex close", gsr_tex_close(tex));
    }
    closed();
}

/* ---- the maker's two forms -------------------------------------------------------------------------------------- */

#define GEN_SHAPES 8u

static void gen(void)
{
    static const uint16_t shapes[GEN_SHAPES][5] = {          /* vh, pitch, texh, rule, row0 */
        { 200, 320, 64, 0, 0 }, { 151, 336, 48, 0, 0 }, { 120, 16, 128, 0, 0 }, { 64, 320, 1, 0, 0 },
        { 2, 320, 256, 0, 0 }, { 200, 320, 64, 280, 0 }, { 90, 320, 64, 300, 160 }, { 117, 320, 255, 200, 83 }
    };
    static uint8_t a[4096], b[4096];
    struct gs__gsr_gen g;
    unsigned i, h, la, lb, k, made = 0, differ = 0;
    uint32_t bytes = 0;

    for (i = 0; i < GEN_SHAPES; ++i)
        for (h = 2; h <= 512; h += 2) {
            for (k = 0; k < sizeof a; ++k)
                a[k] = b[k] = 0xEA;
            gs__gsr_start(&g, shapes[i][1], shapes[i][0], shapes[i][3], shapes[i][4], shapes[i][2], h);
            la = gs__gsr_emit(a, &g);
            lb = gs__gsr_gen(b, shapes[i][1], shapes[i][0], shapes[i][3], shapes[i][4], shapes[i][2], h);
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

static void one_run(struct gsr_run *r, int x, unsigned w, unsigned h, uint32_t tex, unsigned t0, unsigned t1,
                    int top)
{
    r->x = (int16_t)x;
    r->w = (uint16_t)w;
    r->h = (uint16_t)h;
    r->tex = tex;
    r->t0 = (uint16_t)t0;
    r->t1 = (uint16_t)t1;
    r->top = (int16_t)top;
    r->y0 = 0;                  /* the view's rows, all of them (its height: 200) */
    r->y1 = 200;
}

static unsigned col_pixels(uint32_t ram, unsigned x)    /* the pixels drawn in a column of the frame in memory */
{
    unsigned y, n = 0;

    for (y = 0; y < 200u; ++y)
        n += BYTE(ram + (uint32_t)y * 320u + x) != 0;
    return n;
}

static void errors(void)
{
    struct gsr_view v, good;
    struct gsr_info in;
    struct gs_caps caps;
    gss_surface *surf, *plain, *banked;
    gsr_set *set, *s2, *many[9];
    gsr_tex *tex, *t2;
    uint32_t ram, texm, before, two, q, n0, n1;
    unsigned i, e;
    void *at;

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
    fill_texture(texm, 64, SC_TEXBYTES);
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
    good.rule = good.row0 = 0;

    /* gsr_open's refusals */
    v = good;
    v.len = 22;                 /* short of texh */
    sayn("short len", gsr_open(&v, &set));
    v.len = 24;                 /* to texh: a record from before the placement, which is then 0 */
    v.rule = 9999;
    e = gsr_open(&v, &set);
    sayn("len to texh", e);
    if (!e)
        check("close", gsr_close(set));
    v = good;
    v.rule = 8193;
    sayn("rule over", gsr_open(&v, &set));
    v.rule = 8192;
    v.row0 = 8192;
    sayn("row0 over", gsr_open(&v, &set));
    v.row0 = 8191;
    e = gsr_open(&v, &set);
    sayn("placement most", e);
    if (!e)
        check("close", gsr_close(set));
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
    v.y0 = 200;                 /* rows 200 to 209 of 320 x 240: across its bank line, at row 204.8 */
    v.height = 10;
    sayn("surface across banks", gsr_open(&v, &set));
    v.y0 = 205;                 /* rows 205 to 239: the surface's second bank */
    v.height = 35;
    sayn("surface bank 1", gsr_open(&v, &s2));
    v.height = good.height;
    check("plain", gss_alloc(320, 200, GS_I8, GSS_CLEAR, &plain));
    v.y0 = 0;
    v.surf = plain;
    sayn("not bank", gsr_open(&v, &set));
    v.surf = surf;
    v.pitch = 336;
    sayn("surface pitch", gsr_open(&v, &set));

    /* the view in the surface's second bank drawn: a post of 35 rows at x 3, its top at row 205 */
    clear_surface(surf);
    check("tex", gsr_tex_open((void *)texm, SC_TEXBYTES, &tex));
    one_post(&posts[0], 3, 1, 34, 64);
    sayn("bank 1 drawn", gsr_cols(s2, tex, posts, 1));
    check("close", gsr_close(s2));
    check("tex close", gsr_tex_close(tex));
    check("lock", gss_lock(surf, &at));
    sayn("bank 1 top", BYTE((uint32_t)at + 205ul * 320u + 3u) == sc_texel(1, 1));
    for (q = 0, n0 = n1 = 0; q < surf->bytes; ++q)
        if (BYTE((uint32_t)at + q)) {
            if (q < K64)
                ++n0;
            else
                ++n1;
        }
    sayn("bank 1 pixels", n1);
    sayn("bank 0 pixels", n0);
    check("unlock", gss_unlock(surf));

    /* textures: past the 24-bit addresses refused; one across banks taken (the next bank's at ram + 64 KB, a
     * texture of two banks from ram), a column across its bank line refused, the columns beside it drawn */
    sayn("tex 0 bytes", gsr_tex_open((void *)texm, 0, &tex));
    sayn("tex over the addresses", gsr_tex_open((void *)0xFFFF00ul, 0x101ul, &tex));
    sayn("tex null", gsr_tex_open(0, 256, &tex));
    e = gsr_tex_open((void *)0xFFFF00ul, 0x100ul, &tex);
    sayn("tex to the top", e);
    if (!e)
        check("tex close", gsr_tex_close(tex));
    two = mem_or_stop(512, MAF_BANK | MAF_CROSS);
    for (i = 0; i < 4; ++i)
        BYTE(two + K64 - 2u + i) = (uint8_t)(0xA0u + i);
    check("tex two", gsr_tex_open((void *)two, 2ul * K64, &tex));
    v = good;
    v.texh = 4;
    check("open", gsr_open(&v, &set));
    one_post(&posts[0], 20, 1, 100, K64 - 4u);      /* the last column in the first bank */
    one_post(&posts[1], 21, 1, 100, K64);           /* the first in the second */
    one_post(&posts[2], 22, 1, 100, K64 - 2u);      /* across the line */
    one_post(&posts[3], 23, 1, 100, 0);
    sayn("across a bank line", gsr_cols(set, tex, posts, 4));
    in.len = sizeof in;
    check("info", gsr_info(set, &in));
    sayn("across posts", in.posts);
    sayn("bank 0 last", BYTE(ram + 149ul * 320u + 20u) == 0xA1u);  /* the post's last row: texel 3 */
    sayn("bank 1 first", BYTE(ram + 50ul * 320u + 21u) == 0xA2u);  /* its first row: texel 0 */
    sayn("after across", BYTE(ram + 100ul * 320u + 23u));
    check("close", gsr_close(set));
    check("tex close", gsr_tex_close(tex));
    check("free", oodos_call(MEM_FREE, two));
    clear_mem(ram, K64);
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
    in.len = sizeof in;
    check("info", gsr_info(set, &in));
    sayn("past posts", in.posts);
    sayn("before drawn", BYTE(ram + 100ul * 320u + 0u));
    sayn("after drawn", BYTE(ram + 100ul * 320u + 2u));
    check("draw", gsr_cols(set, tex, posts, 1));
    check("info", gsr_info(set, &in));
    sayn("good posts", in.posts);
    in.len = 14;                /* a record from before posts: the rest left alone */
    in.posts = 999;
    check("info", gsr_info(set, &in));
    sayn("info short", in.len == 14 && in.posts == 999);
    one_post(&posts[0], 5, 1, 100, SC_TEXBYTES - 64u);
    sayn("tex last", gsr_cols(set, tex, posts, 1));
    sayn("last drawn", BYTE(ram + 100ul * 320u + 5u) == sc_texel(32, SC_TEXBYTES / 64u - 1u));
    one_post(&posts[0], 6, 1, 100, 0x10000ul);
    sayn("tex high", gsr_cols(set, tex, posts, 1));
    sayn("wrong set", gsr_cols((gsr_set *)tex, tex, posts, 1));
    sayn("wrong tex", gsr_cols(set, (gsr_tex *)set, posts, 1));

    /* gsr_runs's, on the same set: no runs; t1 past texh and t0 past t1 (the runs before drawn, none after); t0 = t1
     * nothing; a texture column past the texture; not a set; a run placed by its own top, its rows exactly */
    sayn("runs n 0", gsr_runs(set, tex, 0, 0));
    sayn("runs none", gsr_runs(set, tex, 0, 3));
    one_run(&runl[0], 40, 1, 100, 0, 0, 64, GSR_TOP_SET);
    one_run(&runl[1], 41, 1, 100, 64, 0, 65, GSR_TOP_SET);
    one_run(&runl[2], 42, 1, 100, 64, 0, 64, GSR_TOP_SET);
    sayn("runs t1 over", gsr_runs(set, tex, runl, 3));
    in.len = sizeof in;
    check("info", gsr_info(set, &in));
    sayn("runs t1 posts", in.posts);
    sayn("runs before drawn", col_pixels(ram, 40));
    sayn("runs after drawn", col_pixels(ram, 42));
    one_run(&runl[0], 43, 1, 100, 0, 10, 5, 0);
    sayn("runs t0 over t1", gsr_runs(set, tex, runl, 1));
    one_run(&runl[0], 44, 1, 100, 0, 20, 20, 0);
    sayn("runs t0 t1 equal", gsr_runs(set, tex, runl, 1));
    sayn("runs equal drawn", col_pixels(ram, 44));
    one_run(&runl[0], 45, 1, 100, SC_TEXBYTES - 63u, 0, 64, 0);
    sayn("runs tex past", gsr_runs(set, tex, runl, 1));
    sayn("runs wrong set", gsr_runs((gsr_set *)tex, tex, runl, 1));
    one_run(&runl[0], 46, 1, 100, 64, 16, 32, 10);   /* rows (16 * 100) / 64 = 25 to 49, at 35 to 59 */
    sayn("runs placed", gsr_runs(set, tex, runl, 1));
    sayn("runs placed first", BYTE(ram + 35ul * 320u + 46u) == sc_texel(16, 1));
    sayn("runs placed last", BYTE(ram + 59ul * 320u + 46u) == sc_texel(31, 1));
    sayn("runs placed pixels", col_pixels(ram, 46));
    check("info", gsr_info(set, &in));
    sayn("runs tables", in.tables);
    sayn("runs table bytes", in.table_bytes > 0);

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

    /* a set's run tables given back by gsr_close; and memory run out while a run's scaler or table is made */
    before = mem_free_pages();
    check("open", gsr_open(&good, &set));
    for (i = 0; i < 40; ++i)
        one_run(&runl[i], (int)i, 1, 2u + 12u * i, 0, 0, 64, GSR_TOP_SET);
    check("draw", gsr_runs(set, tex, runl, 40));
    check("info", gsr_info(set, &in));
    sayn("runs tables made", in.tables);
    check("close", gsr_close(set));
    sayn("runs given back", mem_free_pages() == before);
    /* memory run out with a set's run tables made (one run drawn first) and its blocks full: the scalers of heights
     * 2 to 196 made, then run tables for them until one has no room. Then a run at a height made and one whose table
     * can't be made: the first drawn, GS_E_NOMEM; a run at a height made and one whose scaler can't be made either
     * (200: a scaler of 200 rows, larger than any table of 196 or less): the same, no scaler made. Memory given back,
     * all three drawn. */
    check("open", gsr_open(&good, &set));
    one_run(&runl[0], 3, 1, 100, 0, 0, 64, GSR_TOP_SET);
    check("draw", gsr_runs(set, tex, runl, 1));
    for (i = 0; i < 98u; ++i)
        one_post(&posts[i], 100 + (int)i, 1, 2u + 2u * i, 64u * i);
    check("draw", gsr_cols(set, tex, posts, 98));
    for (i = 0; i < 98u; ++i)
        one_run(&runl[i], 100 + (int)i, 1, 2u + 2u * i, 64u * i, 0, 64, GSR_TOP_SET);
    e = hog();
    n0 = gsr_runs(set, tex, runl, 98);
    in.len = sizeof in;
    check("info", gsr_info(set, &in));
    sayn("runs nomem fill", n0);
    sayn("runs nomem filled", in.posts < 98u);
    q = in.posts;                       /* the run whose table had no room */
    sayn("runs nomem second h", 2u + 2u * (unsigned)q);
    n1 = in.tables;
    two = in.heights;
    one_run(&runl[0], 300, 1, 100, 0, 0, 64, GSR_TOP_SET);
    one_run(&runl[1], 301, 1, 2u + 2u * (unsigned)q, 64u * q, 0, 64, GSR_TOP_SET);
    sayn("runs nomem", gsr_runs(set, tex, runl, 2));
    check("info", gsr_info(set, &in));
    sayn("runs nomem posts", in.posts);
    sayn("runs nomem first", col_pixels(ram, 300));
    sayn("runs nomem second", col_pixels(ram, 301));
    sayn("runs nomem tables", in.tables == n1);
    one_run(&runl[0], 302, 1, 100, 0, 0, 64, GSR_TOP_SET);
    one_run(&runl[1], 303, 1, 200, 64, 0, 64, GSR_TOP_SET);
    sayn("runs nomem scaler", gsr_runs(set, tex, runl, 2));
    check("info", gsr_info(set, &in));
    sayn("runs nomem scaler posts", in.posts);
    sayn("runs nomem scaler first", col_pixels(ram, 302));
    sayn("runs nomem scaler second", col_pixels(ram, 303));
    sayn("runs nomem heights", in.heights == two);
    unhog(e);
    one_run(&runl[0], 304, 1, 100, 0, 0, 64, GSR_TOP_SET);
    one_run(&runl[1], 301, 1, 2u + 2u * (unsigned)q, 64u * q, 0, 64, GSR_TOP_SET);
    one_run(&runl[2], 303, 1, 200, 64, 0, 64, GSR_TOP_SET);
    sayn("runs after nomem", gsr_runs(set, tex, runl, 3));
    check("info", gsr_info(set, &in));
    sayn("runs after nomem posts", in.posts);
    sayn("runs after nomem tables", in.tables - n1);
    sayn("runs after nomem heights", in.heights - two);
    sayn("runs after nomem pixels", col_pixels(ram, 304) + col_pixels(ram, 301) + col_pixels(ram, 303));
    check("close", gsr_close(set));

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

/* 320 runs from x 0, one column each, height h, texels t0 to t1, top `top`: timed as timed() times posts. */
static void rtimed(const char *what, gsr_set *set, gsr_tex *tex, unsigned h, unsigned t0, unsigned t1, int top)
{
    uint32_t t;
    unsigned i, k;

    for (i = 0; i < 320u; ++i)
        one_run(&runl[i], (int)i, 1, h, (uint32_t)(i % 256u) * 64u, t0, t1, top);
    check("warm", gsr_runs(set, tex, runl, 320));
    t = gsi_ms();
    for (k = 0; k < REPS; ++k)
        check("draw", gsr_runs(set, tex, runl, 320));
    say_time(what, REPS, 320, gsi_ms() - t);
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
    fill_texture(texm, 64, SC_TEXBYTES);
    check("tex", gsr_tex_open((void *)texm, SC_TEXBYTES, &tex));
    v.len = sizeof v;
    v.rule = v.row0 = 0;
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

    /* runs: 320 a frame at a few heights and lengths, at the set's centring, placed, split (some rows the scaler's,
     * the rest the plain way) and all the plain way; one object of 60 columns at h 400, split; and 20 sprites of 64
     * columns at mid distance, two runs a column, one call each */
    v.surf = surf;
    v.mem = 0;
    v.pitch = 0;
    check("open", gsr_open(&v, &aset));
    check("lock", gss_lock(surf, 0));
    rtimed("runs h24 t0-64", aset, tex, 24, 0, 64, GSR_TOP_SET);
    rtimed("runs h64 t0-64", aset, tex, 64, 0, 64, GSR_TOP_SET);
    rtimed("runs h128 t0-64", aset, tex, 128, 0, 64, GSR_TOP_SET);
    rtimed("runs h128 t16-48", aset, tex, 128, 16, 48, GSR_TOP_SET);
    rtimed("runs h128 t28-36", aset, tex, 128, 28, 36, GSR_TOP_SET);
    rtimed("runs h200 t0-64", aset, tex, 200, 0, 64, GSR_TOP_SET);
    rtimed("runs h128 placed", aset, tex, 128, 0, 64, 20);
    rtimed("runs h400 split", aset, tex, 400, 0, 64, -150);     /* rows 150-299 the scaler's, 300-349 plain */
    rtimed("runs h400 plain", aset, tex, 400, 0, 64, -320);     /* rows 320-399, none the scaler's (100-299) */
    for (i = 0; i < 60u; ++i)
        one_run(&runl[i], (int)(130u + i), 1, 400, (uint32_t)i * 64u, 0, 64, -150);
    check("warm", gsr_runs(aset, tex, runl, 60));
    t = gsi_ms();
    for (k = 0; k < REPS; ++k)
        check("draw", gsr_runs(aset, tex, runl, 60));
    say_time("object 60 h400 split", REPS, 60, gsi_ms() - t);
    for (i = 0; i < 64u; ++i) {
        one_run(&runl[2u * i], (int)(100u + i), 1, 128, (uint32_t)i * 64u, 0, 24, GSR_TOP_SET);
        one_run(&runl[2u * i + 1u], (int)(100u + i), 1, 128, (uint32_t)i * 64u, 36, 64, GSR_TOP_SET);
    }
    check("warm", gsr_runs(aset, tex, runl, 128));
    t = gsi_ms();
    for (k = 0; k < REPS; ++k)
        for (i = 0; i < 20u; ++i)
            check("draw", gsr_runs(aset, tex, runl, 128));
    say_time("sprites 20 x 64 h128", REPS, 20u * 64u, gsi_ms() - t);
    check("unlock", gss_unlock(surf));
    check("close", gsr_close(aset));
    v.surf = 0;
    v.mem = (void *)ram;
    v.pitch = 320;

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
    else if (same(w, "runs"))
        runscenes(argc > 2 ? number(argv[2]) : 1u);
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
