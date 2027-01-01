/* gsa.c: G5d's test program for the OO-AP's jobs (gs/gsa.h), GSA.APP (COMMAND.816, with EXAMPLE.MC and BAD.MC
 * beside it), linked with oogs.lib and run from the shell by test/oo2/test_ap.cpp with a word saying what to do. Each
 * step says "gsa: <what> <number>..." on the console; where the test reads the machine while GSA still runs, GSA says
 * "GSA: at stage=ADDRESS go=ADDRESS" (hex), sets its stage byte and waits for the test to write the same number into
 * its go byte. EXAMPLE.MC is ooap's own example overlay (ooap issue 29: $80 BSEARCH, $81 IADD, D = A + B in INT32),
 * the emulator's copy at its pin; BAD.MC the same with one byte of its code changed.
 *
 *   GSA caps     gs_init's flags, flags2, ap_fw and ap_features; gsa_open's answer (and gsa_close after it)
 *   GSA batch    one batch: a write of A's and B's 32 INT32s each into a handle, two VADDs (the second reading the
 *                first's D, with a first element not 0, a negative stride, and two rows with a pitch), a read of the
 *                second's D: its 16 values and the batch's results
 *   GSA overlay  the overlay's IADD before the load (its status), gsa_load("EXAMPLE.MC"), IADD over 8 elements: the
 *                load's answer and why, the job's results and its 8 values
 *   GSA bad      EXAMPLE.MC loaded, then gsa_load("BAD.MC"): its answer and why; IADD after it (its status)
 *   GSA go       two batches sent without waiting: an IADD over 8192 elements, then a VADD over 5; waited for the
 *                other way round: each one's answer and results
 *   GSA done     an IADD over 8192 sent, gsa_done asked until 1: its results then ("polled"), and gsa_wait's
 *                answer and results
 *   GSA close    three holds (stage 1, 2, 3) for the test to read the kernel's holder, AP_INFO's flags said at each:
 *                after gsa_close (GS took the card); after gs_shutdown with the card open (GS took it); and after
 *                gs_shutdown with the card the program's own (ooap_open before gsa_open); then ooap_close
 *   GSA checks   the refusals: gsa_open before gs_init, calls before gsa_open, n 0 and 17, a batch's len wrong,
 *                gsa_close twice; and a job naming a handle that doesn't exist (the call 0, the card's status)
 *   GSA wedge    (oogs pull request 39's review) stage 1: the test holds the card from answering (its CONTROL's RUN
 *                cleared); an IADD over 40000 sent by gsa_go, then gsa_wait: its answer ("wedge wait"); stage 2: the
 *                test lets the card go; then closed
 *
 * No printf: numbers by hand.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs.h>
#include <oodos.h>
#include <ooap.h>

#define IADD    0x81u           /* the example overlay's */
#define W4      (OOAP_JW_4 << OOAP_JW_A | OOAP_JW_4 << OOAP_JW_B | OOAP_JW_4 << OOAP_JW_D)
#define BIG     8192u           /* an overlay's job long enough to be out while GSA goes on */
#define WEDGE   40000u          /* GSA wedge's job */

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
    puts_("gsa: ");
    puts_(what);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

static void saykn(const char *what, unsigned long k, unsigned long n)
{
    puts_("gsa: ");
    puts_(what);
    putc_(' ');
    putn(k);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}

static void say(const char *what)
{
    puts_("gsa: ");
    puts_(what);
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

/* A batch's answer and results: "gsa: NAME e status done first index". */
static void results(const char *name, unsigned e, const struct gsa_batch *b)
{
    puts_("gsa: ");
    puts_(name);
    putc_(' ');
    putn(e);
    putc_(' ');
    putn(b->status);
    putc_(' ');
    putn(b->done);
    putc_(' ');
    putn(b->first);
    putc_(' ');
    putn(b->index);
    puts_("\r\n");
}

static void start(void)
{
    check("init", gs_init(GS_VERSION, 0));
    check("open", gsa_open());
}

static void closed(void)
{
    check("shutdown", gs_shutdown());
    say("closed");
}

/* A job of op over count INT32s, four bytes each, A from a, B from b, D from d (one handle h, strides 1). */
static void job(struct gsa_job *j, unsigned op, unsigned count, unsigned h, uint32_t a, uint32_t b, uint32_t d)
{
    unsigned i;
    uint8_t *p = (uint8_t *)j;

    for (i = 0; i < sizeof *j; ++i)
        p[i] = 0;
    j->len = sizeof *j;
    j->op = (uint8_t)op;
    j->fmt = OOAP_FMT_INT32;
    j->wa = j->wb = j->wd = OOAP_JW_4;
    j->count = (uint16_t)count;
    j->a.handle = j->b.handle = j->d.handle = (uint16_t)h;
    j->a.first = a;
    j->b.first = b;
    j->d.first = d;
    j->a.stride = j->b.stride = j->d.stride = 1;
}

static void batch_of(struct gsa_batch *b, const struct gsa_rec *recs, unsigned n)
{
    unsigned i;
    uint8_t *p = (uint8_t *)b;

    for (i = 0; i < sizeof *b; ++i)
        p[i] = 0;
    b->len = sizeof *b;
    b->n = (uint16_t)n;
    b->recs = recs;
}

static volatile uint8_t stage, go;

/* The test's hold: stage n said, and waited for until the test writes n into go. */
static void hold(uint8_t n)
{
    stage = n;
    while (go != n)
        ;
}

static unsigned held(void)
{
    struct {
        uint16_t len, flags, owner;
    } b;

    b.len = sizeof b;
    check("info", oodos_callp(0x1500u, &b));    /* AP_INFO: its flags (APF_CARD 1, APF_HELD 2, APF_MINE 4) */
    return b.flags;
}

/* ---- the steps ------------------------------------------------------------------------------------------------ */

static void caps(void)
{
    struct gs_caps c;
    unsigned e;

    c.len = sizeof c;
    check("init", gs_init(GS_VERSION, &c));
    sayn("flags", c.flags);
    sayn("flags2", c.flags2);
    sayn("ap fw", c.ap_fw);
    sayn("ap features", c.ap_features);
    e = gsa_open();
    sayn("open", e);
    if (!e)
        check("close", gsa_close());
    closed();
}

static int32_t mem[64];
static int32_t res[16];
static struct gsa_rec recs[2];

static void batch(void)
{
    struct gsa_job j;
    struct gsa_batch b;
    unsigned h, i, e;

    start();
    check("alloc", ooap_alloc(256ul * 4u, &h));
    for (i = 0; i < 32u; ++i) {
        mem[i] = (int32_t)(7u * i + 3u);            /* A: elements 0-31 */
        mem[32u + i] = (int32_t)(1000u - 13u * i);  /* B: elements 32-63 */
    }
    /* 1: D(100 + 8r + k) = A(2 + 10r + k) + B(63 - 8r - k), rows r 0-1, k 0-7 */
    job(&j, OOAP_OP_VADD, 8, h, 2, 63, 100);
    j.rows = 2;
    j.a.pitch = 10;
    j.b.stride = -1;
    j.b.pitch = -8;
    j.d.pitch = 8;
    check("pack 1", gsa_pack(&j, &recs[0]));
    /* 2: D(200 + k) = D1(100 + k) + A(5 + 2k), k 0-15 */
    job(&j, OOAP_OP_VADD, 16, h, 100, 5, 200);
    j.b.stride = 2;
    check("pack 2", gsa_pack(&j, &recs[1]));
    batch_of(&b, recs, 2);
    b.in.handle = (uint16_t)h;
    b.in.buf = mem;
    b.in.offset = 0;
    b.in.length = sizeof mem;
    b.out.handle = (uint16_t)h;
    b.out.buf = res;
    b.out.offset = 200u * 4u;
    b.out.length = sizeof res;
    e = gsa_run(&b);
    results("batch", e, &b);
    for (i = 0; i < 16u; ++i)
        saykn("d", i, (unsigned long)res[i]);
    closed();
}

static int32_t ab[16];
static int32_t d8[8];

static void overlay(void)
{
    struct gsa_job j;
    struct gsa_batch b;
    unsigned h, i, e, why = 0x5555;

    start();
    check("alloc", ooap_alloc(24ul * 4u, &h));
    for (i = 0; i < 8u; ++i) {
        ab[i] = (int32_t)(5u * i + 1u);
        ab[8u + i] = (int32_t)(100u * i + 7u);
    }
    check("write", ooap_write(h, 0, ab, sizeof ab));
    job(&j, IADD, 8, h, 0, 8, 16);
    check("pack", gsa_pack(&j, &recs[0]));
    batch_of(&b, recs, 1);
    e = gsa_run(&b);
    results("before", e, &b);
    e = gsa_load("EXAMPLE.MC", &why);
    saykn("load", e, why);
    batch_of(&b, recs, 1);
    b.out.handle = (uint16_t)h;
    b.out.buf = d8;
    b.out.offset = 16u * 4u;
    b.out.length = sizeof d8;
    e = gsa_run(&b);
    results("iadd", e, &b);
    for (i = 0; i < 8u; ++i)
        saykn("d", i, (unsigned long)d8[i]);
    closed();
}

static void bad(void)
{
    struct gsa_job j;
    struct gsa_batch b;
    unsigned h, e, why = 0;

    start();
    check("alloc", ooap_alloc(24ul * 4u, &h));
    check("good", gsa_load("EXAMPLE.MC", &why));
    why = 0x5555;
    e = gsa_load("BAD.MC", &why);
    saykn("bad", e, why);
    job(&j, IADD, 8, h, 0, 8, 16);
    check("pack", gsa_pack(&j, &recs[0]));
    batch_of(&b, recs, 1);
    e = gsa_run(&b);
    results("after", e, &b);
    closed();
}

static void go_(void)
{
    struct gsa_job j;
    struct gsa_batch b1, b2;
    struct gsa_rec r2;
    unsigned h, e;

    start();
    check("alloc", ooap_alloc(3ul * BIG * 4u, &h));
    check("load", gsa_load("EXAMPLE.MC", 0));
    job(&j, IADD, BIG, h, 0, BIG, 2u * BIG);
    check("pack 1", gsa_pack(&j, &recs[0]));
    job(&j, OOAP_OP_VADD, 5, h, 0, 5, 10);
    check("pack 2", gsa_pack(&j, &r2));
    batch_of(&b1, recs, 1);
    batch_of(&b2, &r2, 1);
    sayn("go 1", gsa_go(&b1));
    sayn("go 2", gsa_go(&b2));
    e = gsa_wait(&b2);
    results("second", e, &b2);
    e = gsa_wait(&b1);
    results("first", e, &b1);
    closed();
}

static void done(void)
{
    struct gsa_job j;
    struct gsa_batch b;
    unsigned h, e;
    unsigned long polls = 0;

    start();
    check("alloc", ooap_alloc(3ul * BIG * 4u, &h));
    check("load", gsa_load("EXAMPLE.MC", 0));
    job(&j, IADD, BIG, h, 0, BIG, 2u * BIG);
    check("pack", gsa_pack(&j, &recs[0]));
    batch_of(&b, recs, 1);
    check("go", gsa_go(&b));
    while (!gsa_done(&b))
        ++polls;
    results("polled", 0, &b);
    sayn("polls", polls);
    e = gsa_wait(&b);
    results("wait", e, &b);
    sayn("done again", gsa_done(&b));
    closed();
}

static void close_(void)
{
    const volatile void *where[2];
    unsigned h;

    where[0] = &stage;
    where[1] = &go;
    puts_("GSA: at stage=");
    puth((unsigned long)where[0]);
    puts_(" go=");
    puth((unsigned long)where[1]);
    puts_("\r\n");

    start();                                    /* 1: gsa_close, GS having taken the card */
    check("alloc", ooap_alloc(64, &h));
    check("load", gsa_load("EXAMPLE.MC", 0));
    check("close", gsa_close());
    sayn("held 1", held());
    hold(1);
    check("open 2", gsa_open());                /* 2: gs_shutdown with it open */
    check("shutdown 2", gs_shutdown());
    sayn("held 2", held());
    hold(2);
    check("init 3", gs_init(GS_VERSION, 0));    /* 3: the program's own card: gs_shutdown leaves it */
    check("ooap open", ooap_open());
    check("open 3", gsa_open());
    check("alloc 3", ooap_alloc(64, &h));
    check("close 3", gsa_close());
    sayn("close 3 held", held());
    check("shutdown 3", gs_shutdown());
    sayn("held 3", held());
    hold(3);
    check("ooap close", ooap_close());
    sayn("held 4", held());
    say("closed");
}

static void wedge(void)
{
    struct gsa_job j;
    struct gsa_batch b;
    unsigned h;

    puts_("GSA: at stage=");
    puth((unsigned long)&stage);
    puts_(" go=");
    puth((unsigned long)&go);
    puts_("\r\n");
    start();
    check("alloc", ooap_alloc(3ul * WEDGE * 4u, &h));
    check("load", gsa_load("EXAMPLE.MC", 0));
    job(&j, IADD, WEDGE, h, 0, WEDGE, 2ul * WEDGE);
    check("pack", gsa_pack(&j, &recs[0]));
    batch_of(&b, recs, 1);
    hold(1);                                    /* the card held from answering */
    check("go", gsa_go(&b));
    sayn("wedge wait", gsa_wait(&b));
    hold(2);                                    /* the card let go */
    closed();
}

static void checks(void)
{
    struct gsa_job j;
    struct gsa_batch b;
    unsigned h;

    sayn("open before init", gsa_open());
    check("init", gs_init(GS_VERSION, 0));
    batch_of(&b, recs, 1);
    sayn("run before open", gsa_run(&b));
    sayn("go before open", gsa_go(&b));
    sayn("load before open", gsa_load("EXAMPLE.MC", 0));
    sayn("close before open", gsa_close());
    check("open", gsa_open());
    sayn("open twice", gsa_open());
    check("alloc", ooap_alloc(64, &h));
    job(&j, OOAP_OP_VADD, 4, h, 0, 4, 8);
    check("pack", gsa_pack(&j, &recs[0]));
    batch_of(&b, recs, 0);
    sayn("n 0", gsa_run(&b));
    batch_of(&b, recs, GSA_BATCH_MAX + 1u);
    sayn("n 17", gsa_go(&b));
    batch_of(&b, recs, 1);
    b.len = sizeof b - 1u;
    sayn("len", gsa_run(&b));
    job(&j, OOAP_OP_VADD, 4, 200, 0, 4, 8);     /* handle 200: none */
    check("pack none", gsa_pack(&j, &recs[0]));
    batch_of(&b, recs, 1);
    results("no handle", gsa_run(&b), &b);
    check("close", gsa_close());
    sayn("close twice", gsa_close());
    closed();
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "caps"))
        caps();
    else if (same(w, "batch"))
        batch();
    else if (same(w, "overlay"))
        overlay();
    else if (same(w, "bad"))
        bad();
    else if (same(w, "go"))
        go_();
    else if (same(w, "done"))
        done();
    else if (same(w, "close"))
        close_();
    else if (same(w, "checks"))
        checks();
    else if (same(w, "wedge"))
        wedge();
    else
        say("what?");
    return 0;
}
