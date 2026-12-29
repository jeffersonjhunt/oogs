/* gsj.c: G1's jobs sample and test program, GSJ.816 (and GSJH.816, built with GSJ_HOLD and the walk's hold: test
 * 19), linked with oogs.lib and run from the shell by test/oo2/test_jobs.cpp with a word saying what to do: a view
 * drawn in 8 parts by gsr_cols_at on both CPUs (gs/gsj.h), the jobs' own cases, and the measurement. Each step says
 * "gsj: <what>" on the console, numbers in decimal; where the test reads or writes the program's bytes, it says first
 * "GSJ: at NAME=ADDRESS ..." (hex).
 *
 *   GSJ view    the sample: a 160 x 100 view of a 320 x 200 I8 back buffer (GSS_BANK, held locked by the main thread
 *               for the frames, as a game would), 30 frames each of 160 posts of a texture of 16 KB (64-texel
 *               columns, every height its own), drawn by 8 parts of 20 columns each, each part by gsr_cols_at into
 *               the view's address; each frame cleared first and summed after (a Fletcher sum of its 16,000 bytes,
 *               16 bits each half),
 *               "gsj: frame K SUM". First "gsj: cpus N" (gsj_cpus); then "gsj: errors N" (the parts' failed calls)
 *               and "closed".
 *   GSJ parts   (test 17) 20 rounds of a batch, a local of this function, of 64 parts, each adding 1 to its own
 *               byte; "gsj: parts ones N" and "gsj: parts others M" (the bytes 1 after each round, and those not).
 *               No gs_init: gsj_ needs none.
 *   GSJ wait    (test 18) a batch (a local) of 8 parts, each setting its byte; the first a worker takes holds there
 *               (its stage byte 1) until the test writes its go byte; the main thread waits until a worker has taken
 *               one, then calls gsj_wait, and sets its done byte after; "gsj: wait parts N" (the bytes set).
 *   GSJ close   (test 20) the program's own thread (thrd_create) spinning until the test writes its go byte; then
 *               gsj_open, a batch, gsj_close: "gsj: close returned" and "gsj: close game N" (the game's thread's
 *               stage byte, still 1), then the game's thrd_join: "gsj: close code N".
 *   GSJH lock   (test 19) 8 parts into one locked GSS_BANK surface, parts 0 and 1 each starting with the same new
 *               height (120); the walk holds the first walker to read that height's entry's bank, between its two
 *               reads, and part 1 waits at its start for its go byte: so the test lets part 1 make the height while
 *               part 0 is held, then lets part 0 go. "gsj: lock heights N" (gsr_info's), "gsj: lock before L A" and
 *               "gsj: lock after L A" (the surface's locks and address), "gsj: lock sum S"; then the same posts drawn
 *               again by the main thread alone, "gsj: lock sum1 S", and "gsj: lock heights1 N".
 *   GSJ again   (oogs issue 31) a static batch of 8 parts, each adding 1 to its own byte, gone and polled by gsj_done
 *               until done, then begun again at once (no gsj_wait) for 8 parts on 8 other bytes, gone and waited
 *               for: "gsj: again ones N" and "gsj: again others M" (the 16 bytes 1, and those not). A part that finds
 *               its byte run already sets the byte `twice`, which the test reads (GSJ: at twice=...).
 *   GSJ old     (oogs issue 31) on OODOS 2.16's card, which has no thread calls: "gsj: old status E" and "gsj: old
 *               os cpus N" (OS_STATUS's result and its CPUs), "gsj: old open E" (gsj_open(0)'s result), "gsj: cpus N", then a batch of 8 parts each adding 1 to its byte, begun, gone and waited
 *               for: "gsj: old ones N".
 *   GSJ stack   (oogs issue 31) the measurement of a worker's stack: the view's first frame, every height new, in 8
 *               parts; the first part a worker takes says where a local of its is (sp) and holds (stage 1) until
 *               the test, having filled the worker's stack below it, writes go; it then draws its part (gsr_cols_at,
 *               making each height: the deepest path) and sets wdone, and only then does the main thread wait for the
 *               rest. Stage 2 then holds until the test, having read the stack, writes go2.
 *   GSJ speed   the measurement: the view's 30 frames drawn by the main thread alone and by the jobs, each drawn
 *               once first (every height made), "gsj: time one ms M" and "gsj: time jobs ms M" (gsi_ms), checked by
 *               nothing.
 *
 * No printf: numbers by hand.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs.h>
#include <oodos.h>
#include <threads.h>

#define VW        160u          /* the view */
#define VH        100u
#define PITCH     320u
#define NPARTS    8u
#define PCOLS     (VW / NPARTS)
#define FRAMES    30u
#define TEXBYTES  16384ul       /* 256 columns of 64 */
#define ROUNDS    20u
#define HNEW      120u          /* GSJH lock's new height */

static void putc_(char c)
{
    oodos_call(CON_OUT, (unsigned char)c);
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

static void puth(unsigned long n)
{
    int i;

    for (i = 20; i >= 0; i -= 4)
        putc_("0123456789ABCDEF"[(unsigned)(n >> i) & 15u]);
}

static void sayn(const char *what, unsigned long n)
{
    puts_("gsj: ");
    puts_(what);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

static void saykn(const char *what, unsigned long k, unsigned long n)
{
    puts_("gsj: ");
    puts_(what);
    putc_(' ');
    putn(k);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

static void say(const char *what)
{
    puts_("gsj: ");
    puts_(what);
    puts_("\r\n");
}

/* "GSJ: at NAME=ADDRESS ...": n names and their addresses */
static void at(unsigned n, const char *const *names, const volatile void *const *where)
{
    unsigned i;

    puts_("GSJ: at");
    for (i = 0; i < n; ++i) {
        putc_(' ');
        puts_(names[i]);
        putc_('=');
        puth((unsigned long)where[i]);
    }
    puts_("\r\n");
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static void check(const char *what, unsigned e)
{
    if (e) {
        sayn(what, e);
        gs_shutdown();
        oodos_call(OS_EXIT, 1);
    }
}

#define BYTE(a) (*(uint8_t *)(a))

/* ---- the view: 8 parts by gsr_cols_at ---------------------------------------------------------------------------- */

struct view {
    gsr_set *set;
    gsr_tex *tex;
    unsigned long addr;         /* the view's top left */
    struct gsr_col *posts;
};

static struct gsr_col posts[VW];
static struct view vw;
static volatile uint8_t perr;   /* a part's call failed */
static volatile uint8_t pdone[GSJ_PARTS];

#ifdef GSJ_HOLD
volatile uint8_t gs__hold[4];   /* the walk's hold (gsr_col.s, GSR_HOLD): the height (a word), its claim, its go */
static volatile uint8_t p1go;
#endif

static void strip(void *arg, unsigned part)
{
    struct view *v = (struct view *)arg;
    unsigned n, e;

#ifdef GSJ_HOLD
    if (part == 1u && gs__hold[0])
        while (!p1go)
            ;
#endif
    e = gsr_cols_at(v->set, v->tex, &v->posts[part * PCOLS], PCOLS, v->addr, &n);
    if (e || n != PCOLS)
        perr = 1;
    pdone[part] = 1;
}

static void start(void)
{
    check("init", gs_init(GS_VERSION, 0));
    check("mode", gsd_mode(640, 480));
    check("buffers", gsd_buffers(2, 320, 200, GS_I8));
}

static uint32_t mem_or_stop(unsigned pages)
{
    struct oodos_mem_alloc b;

    b.len = sizeof b;
    b.flags = 0;
    b.pages = pages;
    b.bank = 0;
    check("memory", oodos_callp(MEM_ALLOC, &b));
    return (uint32_t)oodos_x << 16 | oodos_a;
}

/* The texture (each texel its column's and row's, never 0) and a set for the view in the back buffer. */
static void open_view(void)
{
    struct gsr_view v;
    uint32_t m = mem_or_stop((unsigned)(TEXBYTES / 256u)), i;

    for (i = 0; i < TEXBYTES; ++i)
        BYTE(m + i) = (uint8_t)(1u + (unsigned)((i >> 6) * 7u + (i & 63u) * 3u) % 255u);
    check("tex", gsr_tex_open((void *)m, TEXBYTES, &vw.tex));
    v.len = sizeof v;
    v.surf = gsd_back();
    v.mem = 0;
    v.pitch = 0;
    v.x0 = v.y0 = 0;
    v.width = VW;
    v.height = VH;
    v.hmax = 256;
    v.texh = 64;
    v.rule = v.row0 = 0;
    check("open", gsr_open(&v, &vw.set));
    vw.posts = posts;
}

static void frame_posts(unsigned f)
{
    unsigned x;

    for (x = 0; x < VW; ++x) {
        posts[x].x = (int16_t)x;
        posts[x].w = 1;
        posts[x].h = (uint16_t)(8u + (x * 5u + f * 11u) % 240u);
        posts[x].tex = (uint32_t)((x + f) % 256u) * 64u;
    }
}

static void clear_view(void)
{
    unsigned y, x;
    uint8_t *r;

    for (y = 0; y < VH; ++y) {
        r = (uint8_t *)(vw.addr + (uint32_t)y * PITCH);  /* (the view is in one bank: GSS_BANK) */
        for (x = 0; x < VW; ++x)
            r[x] = 0;
    }
}

/* A Fletcher sum of the view's bytes, row by row: two 16-bit sums */
static unsigned long sum_view(void)
{
    unsigned a = 0, b = 0, y, x;
    const uint8_t *r;

    for (y = 0; y < VH; ++y) {
        r = (const uint8_t *)(vw.addr + (uint32_t)y * PITCH);
        for (x = 0; x < VW; ++x) {
            a += r[x];
            b += a;
        }
    }
    return (unsigned long)b << 16 | a;
}

/* One frame by the jobs (a batch, a local here), or by the main thread alone. */
static void draw(int jobs)
{
    struct gsj_batch b;
    unsigned p;

    if (!jobs) {
        for (p = 0; p < NPARTS; ++p)
            strip(&vw, p);
        return;
    }
    b.len = sizeof b;
    gsj_begin(&b);
    check("add", gsj_add(&b, strip, &vw, NPARTS));
    gsj_go(&b);
    gsj_wait(&b);
}

static void view(void)
{
    gss_surface *back;
    void *a;
    unsigned f;

    start();
    open_view();
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    back = gsd_back();
    check("lock", gss_lock(back, &a));
    vw.addr = (unsigned long)a;
    for (f = 0; f < FRAMES; ++f) {
        frame_posts(f);
        clear_view();
        draw(1);
        saykn("frame", f, sum_view());
    }
    sayn("errors", perr);
    check("unlock", gss_unlock(back));
    gsj_close();
    check("shutdown", gs_shutdown());
    say("closed");
}

static void speed(void)
{
    gss_surface *back;
    void *a;
    unsigned f;
    uint32_t t, one = 0, jobs = 0;

    start();
    open_view();
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    back = gsd_back();
    check("lock", gss_lock(back, &a));
    vw.addr = (unsigned long)a;
    for (f = 0; f < FRAMES; ++f) {      /* every height made first */
        frame_posts(f);
        draw(0);
    }
    for (f = 0; f < FRAMES; ++f) {
        frame_posts(f);
        t = gsi_ms();
        draw(0);
        one += gsi_ms() - t;
        t = gsi_ms();
        draw(1);
        jobs += gsi_ms() - t;
    }
    sayn("time one ms", one);
    sayn("time jobs ms", jobs);
    sayn("errors", perr);
    check("unlock", gss_unlock(back));
    gsj_close();
    check("shutdown", gs_shutdown());
    say("closed");
}

/* ---- the jobs' own cases ----------------------------------------------------------------------------------------- */

static uint8_t bytes[GSJ_PARTS];

static void bump(void *arg, unsigned part)
{
    ++((uint8_t *)arg)[part];
}

static void parts(void)
{
    struct gsj_batch b;
    static const char *const names[1] = { "batch" };
    const volatile void *where[1];
    unsigned r, i;
    unsigned long ones = 0, others = 0;

    b.len = sizeof b;
    where[0] = &b;
    at(1, names, where);
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    for (r = 0; r < ROUNDS; ++r) {
        for (i = 0; i < GSJ_PARTS; ++i)
            bytes[i] = 0;
        gsj_begin(&b);
        check("add", gsj_add(&b, bump, bytes, GSJ_PARTS));
        gsj_go(&b);
        gsj_wait(&b);
        if (!gsj_done(&b))
            say("not done");
        for (i = 0; i < GSJ_PARTS; ++i)
            if (bytes[i] == 1)
                ++ones;
            else
                ++others;
    }
    sayn("parts ones", ones);
    sayn("parts others", others);
    gsj_close();
    say("closed");
}

static struct gsj_batch again_b;       /* static, as a game's might be: begun again for each use */
static volatile uint8_t twice;

static void once(void *arg, unsigned part)
{
    if (((uint8_t *)arg)[part])
        twice = 1;
    ++((uint8_t *)arg)[part];
}

static unsigned long ones_in(unsigned n, unsigned long *others)
{
    unsigned i;
    unsigned long ones = 0;

    for (i = 0; i < n; ++i)
        if (bytes[i] == 1)
            ++ones;
        else
            ++*others;
    return ones;
}

static void again(void)
{
    static const char *const names[2] = { "twice", "batch" };
    const volatile void *where[2];
    unsigned long others = 0;
    unsigned i;

    where[0] = &twice;
    where[1] = &again_b;
    at(2, names, where);
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    for (i = 0; i < 2u * NPARTS; ++i)
        bytes[i] = 0;
    again_b.len = sizeof again_b;
    gsj_begin(&again_b);
    check("add", gsj_add(&again_b, once, bytes, NPARTS));
    gsj_go(&again_b);
    while (!gsj_done(&again_b))         /* polled, as a game might, and never waited for */
        ;
    gsj_begin(&again_b);
    check("add", gsj_add(&again_b, once, bytes + NPARTS, NPARTS));
    gsj_go(&again_b);
    gsj_wait(&again_b);
    sayn("again ones", ones_in(2u * NPARTS, &others));
    sayn("again others", others);
    gsj_close();
    say("closed");
}

static void old(void)
{
    struct gsj_batch b;
    uint8_t st[30];
    unsigned long others = 0;
    unsigned i;

    for (i = 0; i < sizeof st; ++i)     /* OODOS's CPUs (OS_STATUS, its block's cpus at 28: OODOS 2.14) */
        st[i] = 0;
    st[0] = (uint8_t)sizeof st;
    i = oodos_callp(0x0004u, st);
    sayn("old status", i);
    sayn("old os cpus", st[0] >= 30u ? (unsigned long)(st[28] | st[29] << 8) : 0ul);
    sayn("old open", gsj_open(0));
    sayn("cpus", gsj_cpus());
    for (i = 0; i < NPARTS; ++i)
        bytes[i] = 0;
    b.len = sizeof b;
    gsj_begin(&b);
    check("add", gsj_add(&b, bump, bytes, NPARTS));
    gsj_go(&b);
    gsj_wait(&b);
    sayn("old ones", ones_in(NPARTS, &others));
    gsj_close();
    say("closed");
}

static volatile uint8_t stage, go, done, wtook;
static thrd_t mainid;

static void mark(void *arg, unsigned part)
{
    (void)arg;
    if (!wtook && thrd_current() != mainid) {   /* (one worker: no other writes wtook) */
        wtook = 1;
        stage = 1;
        while (!go)
            ;
    }
    pdone[part] = 1;
}

static void wait_case(void)
{
    struct gsj_batch b;
    static const char *const names[5] = { "stage", "go", "done", "parts", "batch" };
    const volatile void *where[5];
    unsigned i, n = 0;

    b.len = sizeof b;
    mainid = thrd_current();
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    if (gsj_cpus() < 2u) {
        say("closed");
        return;
    }
    where[0] = &stage;
    where[1] = &go;
    where[2] = &done;
    where[3] = pdone;
    where[4] = &b;
    at(5, names, where);
    gsj_begin(&b);
    check("add", gsj_add(&b, mark, 0, NPARTS));
    gsj_go(&b);
    while (!wtook)                      /* a worker has taken a part (and holds there) */
        ;
    gsj_wait(&b);
    done = 1;
    for (i = 0; i < NPARTS; ++i)
        n += pdone[i];
    sayn("wait parts", n);
    gsj_close();
    say("closed");
}

static volatile uint8_t wdone, go2;
static volatile uint32_t sp;

static void deep(void *arg, unsigned part)
{
    volatile uint8_t here = 0;

    if (!wtook && thrd_current() != mainid) {   /* (one worker: no other writes wtook) */
        wtook = 1;
        sp = (uint32_t)(unsigned long)&here;
        stage = 1;
        while (!go)
            ;
        strip(arg, part);
        wdone = 1;
        return;
    }
    strip(arg, part);
}

static void stack_case(void)
{
    struct gsj_batch b;
    static const char *const names[4] = { "stage", "go", "sp", "go2" };
    const volatile void *where[4];
    gss_surface *back;
    void *a;

    mainid = thrd_current();
    start();
    open_view();
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    if (gsj_cpus() < 2u) {
        say("closed");
        return;
    }
    back = gsd_back();
    check("lock", gss_lock(back, &a));
    vw.addr = (unsigned long)a;
    frame_posts(0);
    clear_view();
    where[0] = &stage;
    where[1] = &go;
    where[2] = &sp;
    where[3] = &go2;
    at(4, names, where);
    b.len = sizeof b;
    gsj_begin(&b);
    check("add", gsj_add(&b, deep, &vw, NPARTS));
    gsj_go(&b);
    while (!wdone)                      /* the worker's part first, alone: every height it meets new */
        ;
    gsj_wait(&b);
    sayn("errors", perr);
    stage = 2;
    while (!go2)
        ;
    check("unlock", gss_unlock(back));
    gsj_close();
    check("shutdown", gs_shutdown());
    say("closed");
}

static volatile uint8_t gstage, ggo;

static void nothing(void *arg, unsigned part)
{
    (void)arg;
    pdone[part] = 1;
}

static int game(void *arg)
{
    (void)arg;
    gstage = 1;
    while (!ggo)
        ;
    return 42;
}

static void close_case(void)
{
    struct gsj_batch b;
    static const char *const names[2] = { "stage", "go" };
    const volatile void *where[2];
    thrd_t g;
    int code = -1;

    where[0] = &gstage;
    where[1] = &ggo;
    at(2, names, where);
    if (thrd_create(&g, game, 0) != thrd_success) {
        say("no thread");
        return;
    }
    while (!gstage)
        ;
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    b.len = sizeof b;
    gsj_begin(&b);
    check("add", gsj_add(&b, nothing, 0, NPARTS));
    gsj_go(&b);
    gsj_wait(&b);
    gsj_close();
    say("close returned");
    sayn("close game", gstage);
    if (thrd_join(g, &code) != thrd_success)
        say("close no join");
    sayn("close code", (unsigned long)(unsigned)code);
    say("closed");
}

#ifdef GSJ_HOLD
static void lock_case(void)
{
    static const unsigned heights[4] = { 40, 60, 80, 100 };
    static const char *const names[3] = { "hold", "p1go", "parts" };
    const volatile void *where[3];
    struct gsr_info in;
    gss_surface *back;
    void *a;
    unsigned x;

    start();
    open_view();
    check("jobs", gsj_open(0));
    sayn("cpus", gsj_cpus());
    for (x = 0; x < VW; ++x) {
        posts[x].x = (int16_t)x;
        posts[x].w = 1;
        posts[x].h = (uint16_t)(x % PCOLS ? heights[x % 4u] : HNEW);    /* parts 0 and 1 start with HNEW: */
        posts[x].tex = (uint32_t)(x % 256u) * 64u;                       /* so do the others, but they come later */
    }
    for (x = 2; x < NPARTS; ++x)
        posts[x * PCOLS].h = heights[x % 4u];       /* only parts 0 and 1 meet HNEW */
    check("warm", gsr_cols(vw.set, vw.tex, posts + 1, 4));      /* heights 60, 80, 100, 40 made */
    back = gsd_back();
    check("lock", gss_lock(back, &a));
    vw.addr = (unsigned long)a;
    clear_view();
    saykn("lock before", back->locks, (unsigned long)back->addr);
    gs__hold[0] = (uint8_t)HNEW;
    gs__hold[1] = 0;
    where[0] = gs__hold;
    where[1] = &p1go;
    where[2] = pdone;
    at(3, names, where);
    draw(1);
    saykn("lock after", back->locks, (unsigned long)back->addr);
    sayn("errors", perr);
    in.len = sizeof in;
    check("info", gsr_info(vw.set, &in));
    sayn("lock heights", in.heights);
    sayn("lock sum", sum_view());
    gs__hold[0] = 0;
    clear_view();
    draw(0);
    sayn("lock sum1", sum_view());
    check("info", gsr_info(vw.set, &in));
    sayn("lock heights1", in.heights);
    check("unlock", gss_unlock(back));
    gsj_close();
    check("shutdown", gs_shutdown());
    say("closed");
}
#endif

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "view"))
        view();
    else if (same(w, "speed"))
        speed();
    else if (same(w, "parts"))
        parts();
    else if (same(w, "wait"))
        wait_case();
    else if (same(w, "close"))
        close_case();
    else if (same(w, "again"))
        again();
    else if (same(w, "old"))
        old();
    else if (same(w, "stack"))
        stack_case();
#ifdef GSJ_HOLD
    else if (same(w, "lock"))
        lock_case();
#endif
    else
        say("what?");
    return 0;
}
