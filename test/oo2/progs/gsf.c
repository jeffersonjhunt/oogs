/* gsf.c: gs_fixed's test program (oogs issue 37), run from the shell by test/oo2/test_fixed.cpp: GSF.816, built as
 * any program and linked with oogs.lib, and GSFM.816, the same built with cl65 -muldiv and linked with
 * oogs-muldiv.lib (test/oo2/tests.cmake). Each says "gsf: <what>" on the console, numbers in decimal; where the test
 * reads or writes its bytes it says first "GSF: at NAME=ADDRESS ..." (hex).
 *
 *   GSF run SEED ROUNDS   the stream of gsf_cases.h's pairs from SEED, ROUNDS rounds of GSF_N: each round's a and
 *                         b, gsf_mul(a, b) and gsf_div(a, b) in the arrays a, b, m and d; "gsf: round R" after
 *                         each (R from 1), and then it waits until the test, having read them, writes R to its go
 *                         byte. "gsf: done" at the end.
 *   GSF time REPS         the measurement: GSF_N seeded pairs (seed 1), each multiplied, divided, and given to an
 *                         empty function of the same form, REPS times over: "gsf: time WHAT calls C ms M" (gsi_ms,
 *                         the machine's own clock), checked by nothing.
 *
 * No printf: numbers by hand.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs.h>
#include <oodos.h>

#include "gsf_cases.h"

#define GSF_N 1024u

static uint32_t a[GSF_N], b[GSF_N], m[GSF_N], d[GSF_N];
static volatile uint8_t go;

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
    char t[11];
    int i = 0;

    do {
        t[i++] = (char)('0' + (unsigned)(n % 10u));
        n /= 10u;
    } while (n);
    while (i)
        putc_(t[--i]);
}
static void puth(unsigned long n)
{
    int i;

    for (i = 20; i >= 0; i -= 4)
        putc_("0123456789ABCDEF"[(unsigned)(n >> i) & 15u]);
}
static void say(const char *what)
{
    puts_("gsf: ");
    puts_(what);
    puts_("\r\n");
}
static void sayn(const char *what, unsigned long n)
{
    puts_("gsf: ");
    puts_(what);
    putc_(' ');
    putn(n);
    puts_("\r\n");
}
static unsigned long number(const char *s)
{
    unsigned long n = 0;

    while (*s >= '0' && *s <= '9')
        n = n * 10u + (unsigned)(*s++ - '0');
    return n;
}
static int same(const char *x, const char *y)
{
    while (*x && *x == *y) {
        ++x;
        ++y;
    }
    return *x == *y;
}

static void run(uint32_t seed, unsigned rounds)
{
    const unsigned long edges = (unsigned long)GSF_EDGES * GSF_EDGES;
    unsigned long k = 0;
    unsigned r, i;

    puts_("GSF: at a=");
    puth((unsigned long)a);
    puts_(" b=");
    puth((unsigned long)b);
    puts_(" m=");
    puth((unsigned long)m);
    puts_(" d=");
    puth((unsigned long)d);
    puts_(" go=");
    puth((unsigned long)&go);
    puts_("\r\n");
    for (r = 1; r <= rounds; ++r) {
        for (i = 0; i < GSF_N; ++i, ++k) {
            if (k < edges) {
                a[i] = gsf_edges[(unsigned)(k / GSF_EDGES)];
                b[i] = gsf_edges[(unsigned)(k % GSF_EDGES)];
            } else {
                gsf_pair(&seed, &a[i], &b[i]);
            }
            m[i] = (uint32_t)gsf_mul((gsf_t)a[i], (gsf_t)b[i]);
            d[i] = (uint32_t)gsf_div((gsf_t)a[i], (gsf_t)b[i]);
        }
        sayn("round", r);
        while (go != (uint8_t)r)
            ;
    }
    say("done");
}

/* The measurement's empty call, of gsf_mul's form, so its loop's cost can be taken off. */
static gsf_t none(gsf_t x, gsf_t y)
{
    return x ^ y;
}

static void timed(const char *what, gsf_t (*f)(gsf_t, gsf_t), unsigned reps)
{
    uint32_t t0, sink = 0;
    unsigned r, i;

    t0 = gsi_ms();
    for (r = 0; r < reps; ++r)
        for (i = 0; i < GSF_N; ++i)
            sink += (uint32_t)f((gsf_t)a[i], (gsf_t)b[i]);
    t0 = gsi_ms() - t0;
    puts_("gsf: time ");
    puts_(what);
    puts_(" calls ");
    putn((unsigned long)reps * GSF_N);
    puts_(" ms ");
    putn(t0);
    puts_(" sink ");
    puth(sink);
    puts_("\r\n");
}

static void time_(unsigned reps)
{
    uint32_t seed = 1;
    unsigned i;

    for (i = 0; i < GSF_N; ++i)
        gsf_pair(&seed, &a[i], &b[i]);
    timed("none", none, reps);
    timed("mul", gsf_mul, reps);
    timed("div", gsf_div, reps);
    say("timed");
}

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";

    if (same(w, "run") && argc > 3)
        run((uint32_t)number(argv[2]), (unsigned)number(argv[3]));
    else if (same(w, "time") && argc > 2)
        time_((unsigned)number(argv[2]));
    else
        say("what?");
    return 0;
}
