/* gsx.c: G3's test program, GSX.816, linked with oogs.lib and run from the shell by test/oo2/test_xfer.cpp with a
 * word saying what to do: transfers by DMA and through the aperture, and loads from files. Each step says
 * "gsx: <what>" on the console and, where the test reads the card, waits for a key after saying it. Numbers are said
 * in decimal. The files are mkdata.py's, in SYSTEM:/GS: each byte i of them is PAT(i).
 *
 *   GSX mem     three 256 x 256 I8 surfaces, A, B and C, and 64 KB of the program's memory holding PAT(i): A written
 *               by GST_DMA and read back into the memory (cleared first), B the same by GST_APERTURE, each pattern
 *               its own (PAT(i), PAT(i) ^ $55); C by GST_AUTO: the whole surface (PAT(i) ^ $AA, by DMA: out of the
 *               aperture after), then an 8 x 4 block of $11 at (16, 16) (by the aperture: mapped after), then by
 *               GST_DMA 8 rows of 128 at (64, 100) from rows 512 bytes apart in memory (row k from byte 512k); then
 *               the refusals: GST_DMA on a locked surface (GS_E_STATE), GST_AUTO on it (the aperture: the lock and
 *               its address kept), gst_path(3) (GS_E_BADARG); the handles said, "mem" and a key
 *   GSX file    256 x 256 surfaces P and Q, and 64 x 64 T: P loaded whole from PAT64.I8 by its path; Q's rows
 *               100-107 from an open handle at offset 25,600 (the file's first 2,048 bytes), then from the same
 *               handle the next 512 bytes at offset 0 (the position past the first), then by path from byte 60,000
 *               of the file 1,000 bytes at offset 51,200; the refusals: the handle closed (GS_E_NOTFOUND), SHORT.I8
 *               (1,000 bytes) for 2,000 and from byte 1,000 (GS_E_BADARG), PAT64.I8 into T (the rest of the file
 *               past it: OODOS's GS_E_BADARG) and 5,000 bytes into it (GS's), T locked (GS_E_STATE), a file not
 *               there (GS_E_NOTFOUND); "file" and a key
 *   GSX big     every byte of memory the program can have taken (blocks of 256, 16 and 1 pages), its free memory
 *               said (MEM_INFO, bytes), then BIG.I8 (640 x 480, 307,200 bytes) loaded into a 640 x 480 surface by
 *               its path; "big" and a key
 *   GSX bench   the measurement: a 256 x 256 I8 surface (64 KB) loaded by VID_FLOAD, by FS_READ into memory and then
 *               VID_WRITE, and through the aperture, cold (the file's first read) and warm (BENCH times each), each
 *               said in milliseconds ("gsx: time WHAT N ms M"); FS_READ in pieces of 32 KB, 4 KB and 512 bytes, and
 *               C's fread(); then small rectangles by DMA and by the aperture
 *
 * No printf (the C library's streams kept out, but for the measurement's fread): numbers by hand.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs.h>
#include <oodos.h>
#include <stdio.h>              /* (the measurement's fread alone) */

#define OS_EXIT_   0x0001u
#define CON_OUT_   0x0100u
#define CON_IN_    0x0101u

#define PAT(i) ((uint8_t)((i) + ((i) >> 8) * 3u + ((i) >> 16) * 7u))
#define K64 65536ul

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
    puts_("gsx: ");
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
}

static void closed(void)
{
    check("shutdown", gs_shutdown());
    say("closed");
}

static gss_surface *surface(unsigned w, unsigned h)
{
    gss_surface *s;

    check("alloc", gss_alloc(w, h, GS_I8, GSS_CLEAR, &s));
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

/* `pages` of memory (MEM_ALLOC), with `flags`: its 24-bit address, or 0 with *e the error. */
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

/* 64 KB of the program's memory, on a bank's start. */
static uint32_t mem64(void)
{
    unsigned e;
    uint32_t m = mem_alloc(256, MAF_BANK, &e);

    check("memory", e);
    return m;
}

#define BYTE(a) (*(uint8_t *)(a))

static void pattern(uint32_t mem, uint8_t x)
{
    uint32_t i;

    for (i = 0; i < K64; ++i)
        BYTE(mem + i) = PAT(i) ^ x;
}

static void clear(uint32_t mem)
{
    uint32_t i;

    for (i = 0; i < K64; ++i)
        BYTE(mem + i) = 0;
}

static unsigned differ(uint32_t mem, uint8_t x)
{
    uint32_t i;
    unsigned n = 0;

    for (i = 0; i < K64; ++i)
        n += BYTE(mem + i) != (uint8_t)(PAT(i) ^ x);
    return n;
}

/* ---- the steps ------------------------------------------------------------------------------------------------ */

static void mem(void)
{
    gss_surface *a, *b, *c;
    uint32_t m;
    void *at, *at2;
    unsigned k;

    start();
    sayn("rect", (gs_caps()->flags & GSC_RECT) != 0);
    a = surface(256, 256);
    b = surface(256, 256);
    c = surface(256, 256);
    m = mem64();

    pattern(m, 0);
    check("path dma", gst_path(GST_DMA));
    sayn("dma up", gst_upload(a, rect(0, 0, 256, 256), (void *)m, 0));
    sayn("dma mapped", (a->flags & GSS_MAPPED) != 0);
    clear(m);
    sayn("dma down", gst_download(a, rect(0, 0, 256, 256), (void *)m, 0));
    sayn("dma differ", differ(m, 0));

    pattern(m, 0x55);
    check("path aperture", gst_path(GST_APERTURE));
    sayn("ap up", gst_upload(b, rect(0, 0, 256, 256), (void *)m, 0));
    sayn("ap mapped", (b->flags & GSS_MAPPED) != 0);
    clear(m);
    sayn("ap down", gst_download(b, rect(0, 0, 256, 256), (void *)m, 0));
    sayn("ap differ", differ(m, 0x55));

    pattern(m, 0xAA);
    check("path auto", gst_path(GST_AUTO));
    sayn("auto up", gst_upload(c, rect(0, 0, 256, 256), (void *)m, 0));
    sayn("auto mapped", (c->flags & GSS_MAPPED) != 0);
    for (k = 0; k < 32; ++k)
        BYTE(m + k) = 0x11;
    sayn("small up", gst_upload(c, rect(16, 16, 8, 4), (void *)m, 0));
    sayn("small mapped", (c->flags & GSS_MAPPED) != 0);
    pattern(m, 0);
    check("path dma", gst_path(GST_DMA));
    sayn("pitch up", gst_upload(c, rect(64, 100, 128, 8), (void *)m, 512));

    check("lock", gss_lock(c, &at));
    sayn("locked dma", gst_upload(c, rect(0, 0, 256, 256), (void *)m, 0));
    check("path auto", gst_path(GST_AUTO));
    sayn("locked auto", gst_download(c, rect(0, 0, 256, 256), (void *)m, 0));
    check("lock again", gss_lock(c, &at2));
    sayn("lock kept", c->locks == 2 && at == at2);
    check("unlock", gss_unlock(c));
    check("unlock", gss_unlock(c));
    sayn("path 3", gst_path(3));

    sayn("a", a->handle);
    sayn("b", b->handle);
    sayn("c", c->handle);
    wait_key("mem");
    closed();
}

#define FILE_PAT   "SYSTEM:/GS/PAT64.I8"
#define FILE_SHORT "SYSTEM:/GS/SHORT.I8"

static unsigned open_(const char *path, unsigned *fh)
{
    struct oodos_fs_open o;
    unsigned e;

    o.len = sizeof o;
    o.mode = FSO_READ;
    o.path = path;
    e = oodos_callp(FS_OPEN, &o);
    *fh = e ? 0 : oodos_a;
    return e;
}

static void file(void)
{
    gss_surface *p, *q, *t;
    uint32_t n;
    unsigned fh;
    void *at;

    start();
    p = surface(256, 256);
    q = surface(256, 256);
    t = surface(64, 64);

    sayn("path", gst_fload_path(p, FILE_PAT, 0, 0, 0, &n));
    sayn("path loaded", n);
    sayn("path mapped", (p->flags & GSS_MAPPED) != 0);

    check("open", open_(FILE_PAT, &fh));
    sayn("offset", gst_fload(q, fh, 100ul * 256u, 2048, &n));
    sayn("offset loaded", n);
    sayn("next", gst_fload(q, fh, 0, 512, &n));
    sayn("next loaded", n);
    sayn("at", gst_fload_path(q, FILE_PAT, 60000ul, 200ul * 256u, 1000, &n));
    sayn("at loaded", n);

    check("close", oodos_call(FS_CLOSE, fh));
    sayn("closed handle", gst_fload(q, fh, 0, 256, &n));
    sayn("short length", gst_fload_path(q, FILE_SHORT, 0, 0, 2000, &n));
    sayn("short at", gst_fload_path(q, FILE_SHORT, 1000, 0, 0, &n));
    sayn("small rest", gst_fload_path(t, FILE_PAT, 0, 0, 0, &n));
    sayn("small length", gst_fload_path(t, FILE_PAT, 0, 0, 5000, &n));
    check("lock", gss_lock(t, &at));
    sayn("locked", gst_fload_path(t, FILE_PAT, 0, 0, 256, &n));
    check("unlock", gss_unlock(t));
    sayn("missing", gst_fload_path(t, "SYSTEM:/GS/NONE.I8", 0, 0, 0, &n));

    sayn("p", p->handle);
    sayn("q", q->handle);
    sayn("t", t->handle);
    wait_key("file");
    closed();
}

static void big(void)
{
    static const unsigned sizes[3] = { 256, 16, 1 };
    struct oodos_mem_info mi;
    gss_surface *s;
    uint32_t n, taken = 0;
    unsigned i, e;

    start();
    s = surface(640, 480);
    for (i = 0; i < 3; ++i)
        while (mem_alloc(sizes[i], MAF_CROSS, &e))
            taken += sizes[i];
    mi.len = sizeof mi;
    check("info", oodos_callp(MEM_INFO, &mi));
    sayn("taken", taken * 256ul);
    sayn("free", (uint32_t)mi.free * 256ul);
    sayn("big", gst_fload_path(s, "SYSTEM:/GS/BIG.I8", 0, 0, 0, &n));
    sayn("big loaded", n);
    sayn("s", s->handle);
    wait_key("big done");
    closed();
}

/* ---- the measurement ------------------------------------------------------------------------------------------ */

#define BENCH 8u

static void say_time(const char *what, unsigned reps, uint32_t ms)
{
    line_start("time ");
    puts_(what);
    putc_(' ');
    putn(reps);
    puts_(" ms ");
    putn(ms);
    puts_("\r\n");
}

/* The file's 64 KB from its start into memory by FS_READ, in reads of `piece` bytes (a read stays in one bank). */
static void read_by(unsigned fh, uint32_t m, unsigned piece)
{
    struct oodos_fs_seek k;
    struct oodos_fs_rw r;
    uint32_t h;

    k.len = sizeof k;
    k.handle = fh;
    k.offset = 0;
    k.whence = FSS_SET;
    check("seek", oodos_callp(FS_SEEK, &k));
    for (h = 0; h < K64; h += piece) {
        r.len = sizeof r;
        r.handle = fh;
        r.buf = (void *)(m + h);
        r.count = piece;
        r.done = 0;
        check("read", oodos_callp(FS_READ, &r));
        if (r.done != piece)
            check("read short", 1);
    }
}

static void read64(unsigned fh, uint32_t m)
{
    read_by(fh, m, 32768u);
}

/* The same by C's fread(): through the stream's buffer. */
static void c_fread64(FILE *f, uint32_t m)
{
    unsigned h;

    rewind(f);
    for (h = 0; h < 2; ++h)
        if (fread((void *)(m + h * 32768ul), 1, 32768u, f) != 32768u)
            check("c fread", 1);
}

static void fload64(gss_surface *s, unsigned fh)
{
    struct oodos_fs_seek k;
    uint32_t n;

    k.len = sizeof k;
    k.handle = fh;
    k.offset = 0;
    k.whence = FSS_SET;
    check("seek", oodos_callp(FS_SEEK, &k));
    check("fload", gst_fload(s, fh, 0, 0, &n));
}

static void up64(gss_surface *s, uint32_t m)
{
    check("upload", gst_upload(s, rect(0, 0, 256, 256), (void *)m, 0));
}

/* `n` bytes, 16 to 1,024, as rows of 16 to 256 bytes at the surface's top left. */
static void small(gss_surface *s, uint32_t m, unsigned n)
{
    check("small", n <= 256 ? gst_upload(s, rect(0, 0, n, 1), (void *)m, 0)
                            : gst_upload(s, rect(0, 0, 256, n >> 8), (void *)m, 0));
}

#define ROWS 256u

static void bench(void)
{
    static const unsigned sizes[6] = { 16, 64, 128, 256, 512, 1024 };
    gss_surface *s;
    uint32_t m, t;
    unsigned fa, fb, k, i;
    FILE *f;

    start();
    s = surface(256, 256);
    m = mem64();
    pattern(m, 0);
    check("open", open_("SYSTEM:/GS/PAT64.I8", &fa));
    check("open", open_("SYSTEM:/GS/PAT64B.I8", &fb));

    /* cold: each file's first read from the card */
    t = gsi_ms();
    fload64(s, fa);
    say_time("fload cold", 1, gsi_ms() - t);
    t = gsi_ms();
    read64(fb, m);
    say_time("read cold", 1, gsi_ms() - t);

    /* warm: the files in OODOS's sector cache */
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        fload64(s, fa);
    say_time("fload", BENCH, gsi_ms() - t);
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        read64(fb, m);
    say_time("read", BENCH, gsi_ms() - t);
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        read_by(fb, m, 4096u);
    say_time("read 4k", BENCH, gsi_ms() - t);
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        read_by(fb, m, 512u);
    say_time("read 512", BENCH, gsi_ms() - t);
    f = fopen("SYSTEM:/GS/PAT64B.I8", "rb");
    if (!f)
        check("c fopen", 1);
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        c_fread64(f, m);
    say_time("c fread", BENCH, gsi_ms() - t);
    fclose(f);
    check("path dma", gst_path(GST_DMA));
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        up64(s, m);
    say_time("write", BENCH, gsi_ms() - t);
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k) {
        read64(fb, m);
        up64(s, m);
    }
    say_time("read write", BENCH, gsi_ms() - t);
    check("path aperture", gst_path(GST_APERTURE));
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k)
        up64(s, m);
    say_time("aperture", BENCH, gsi_ms() - t);
    t = gsi_ms();
    for (k = 0; k < BENCH; ++k) {
        read64(fb, m);
        up64(s, m);
    }
    say_time("read aperture", BENCH, gsi_ms() - t);

    /* small rectangles: ROWS times each, by DMA and by the aperture (the surface kept mapped between) */
    for (i = 0; i < 6; ++i) {
        line_start("time small ");
        putn(sizes[i]);
        puts_(" reps ");
        putn(ROWS);
        check("path dma", gst_path(GST_DMA));
        t = gsi_ms();
        for (k = 0; k < ROWS; ++k)
            small(s, m, sizes[i]);
        puts_(" dma ");
        putn(gsi_ms() - t);
        check("path aperture", gst_path(GST_APERTURE));
        t = gsi_ms();
        for (k = 0; k < ROWS; ++k)
            small(s, m, sizes[i]);
        puts_(" aperture ");
        putn(gsi_ms() - t);
        puts_("\r\n");
    }
    oodos_call(FS_CLOSE, fa);
    oodos_call(FS_CLOSE, fb);
    closed();
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "mem"))
        mem();
    else if (same(w, "file"))
        file();
    else if (same(w, "big"))
        big();
    else if (same(w, "bench"))
        bench();
    else
        say("what?");
    return 0;
}
