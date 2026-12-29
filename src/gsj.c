/* gsj.c: OOGS's jobs (gs/gsj.h): a batch's parts run on the workers and on the caller of gsj_wait, by the oocs wiki's
 * "OODOS threads and OOGS jobs", section 8. It uses none of GS's state and no gs_init: only oocc's <threads.h> and
 * OODOS's TH_WAIT and TH_WAKE (<oodos.h>), and gsj_rmw.s's locked instructions.
 *
 * Every value one CPU reads while the other writes is a byte (a plain 16-bit store can be read half-written):
 *
 *   gen        the generation: gsj_go advances it (never to QUIT), gsj_close sets QUIT. A worker sleeps in TH_WAIT
 *              while it is the value it last saw.
 *   live       1 while the batch at `cur` may be entered. gsj_go writes cur, then live, then gen; a worker that sees
 *              live reads cur after it, and each CPU's stores land in order on the card's one store.
 *   busy       the workers inside a batch: a worker adds 1 (locked INC) before it looks at live, and takes it off
 *              (locked DEC) after its last look at the batch. gsj_wait clears live, then waits for busy to be 0, so a
 *              batch is never read once gsj_wait has returned (it may be a local, gone after).
 *   the batch  a bit a part (claimed by a locked TSB: one caller takes it), the count of parts left (a locked DEC:
 *              the one that brings it to 0 wakes gsj_wait, if it sleeps), and "main waits".
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <threads.h>
#include <oodos.h>
#include "gs.h"

#define QUIT        0xFFu
#define OP_TSB      0x0C00u     /* gsj_rmw.s's opcodes (absolute) */
#define OP_INC      0xEE00u
#define OP_DEC      0xCE00u
#define SPIN        200u        /* plain reads before giving way, waiting for busy */

#define ST_BEGUN    0x5Au       /* the batch's state */
#define ST_GONE     0x5Bu
#define ST_WAITED   0x5Cu

#define OS_STATUS_  0x0004u     /* OODOS's OS_STATUS, its block's cpus at 28 (interface 7, OODOS 2.14) */
#define STB_CPUS    28u

unsigned gs__gsj_rmw(volatile uint8_t *b, unsigned op);

struct job {
    void (*fn)(void *arg, unsigned part);
    void *arg;
    uint8_t first, parts;       /* the batch's parts first to first + parts - 1 */
};

/* struct gsj_batch's 78 bytes after len */
struct batch {
    uint16_t len;
    uint8_t state;
    uint8_t nparts;
    volatile uint8_t left;      /* the parts not finished */
    volatile uint8_t waits;     /* gsj_wait may be asleep on left */
    uint8_t njobs;
    uint8_t spare;
    volatile uint8_t claim[GSJ_PARTS / 8u];
    struct job job[GSJ_JOBS];
};

typedef char gs__gsj_fits[sizeof (struct batch) <= sizeof (struct gsj_batch) ? 1 : -1];

static volatile uint8_t gen, live, busy;
static struct batch *volatile cur;
static struct batch *out;       /* the batch gone and not waited for (the main thread's own) */
static thrd_t ids[GSJ_WORKERS];
static uint8_t workers, ncpus;

/* ---- OODOS ------------------------------------------------------------------------------------------------------ */

/* Asleep while the byte at p is v (TH_WAIT, no limit); back at once if it isn't. */
static void sleep_while(volatile uint8_t *p, uint8_t v)
{
    struct oodos_th_wait w;

    w.len = sizeof w;
    w.flags = TWF_BYTE;
    w.addr = p;
    w.value = v;
    w.ms = 0;
    if (oodos_callp(TH_WAIT, &w))
        thrd_yield();
}

/* Every thread asleep on p woken (TH_WAKE, count 0: all). */
static void wake(volatile uint8_t *p)
{
    oodos_call(TH_WAKE, (unsigned long)p);
}

static unsigned os_cpus(void)
{
    uint8_t b[STB_CPUS + 2u];
    unsigned i;

    for (i = 0; i < sizeof b; ++i)
        b[i] = 0;
    b[0] = (uint8_t)sizeof b;
    if (oodos_callp(OS_STATUS_, b) || b[0] < STB_CPUS + 2u)
        return 1;
    i = b[STB_CPUS] | b[STB_CPUS + 1u] << 8;
    return i ? i : 1;
}

/* ---- the parts -------------------------------------------------------------------------------------------------- */

static void run(struct batch *b, unsigned p)
{
    const struct job *j = b->job;

    while (p >= (unsigned)j->first + j->parts)
        ++j;
    j->fn(j->arg, p - j->first);
}

/* Every part of b not yet claimed, claimed and run; the one that finishes the last wakes gsj_wait. */
static void take(struct batch *b)
{
    unsigned p, n = b->nparts;
    uint8_t m;

    for (p = 0; p < n; ++p) {
        m = (uint8_t)(1u << (p & 7u));
        if (b->claim[p >> 3] & m)
            continue;           /* (a plain look first: taken already) */
        if (!gs__gsj_rmw(&b->claim[p >> 3], OP_TSB | m))
            continue;
        run(b, p);
        if (gs__gsj_rmw(&b->left, OP_DEC) && b->waits)
            wake(&b->left);
    }
}

static int worker(void *arg)
{
    uint8_t seen = (uint8_t)(unsigned long)arg;

    for (;;) {
        while (gen == seen)
            sleep_while(&gen, seen);
        seen = gen;
        if (seen == QUIT)
            return 0;
        gs__gsj_rmw(&busy, OP_INC);
        if (live)
            take(cur);
        gs__gsj_rmw(&busy, OP_DEC);
    }
}

/* ---- the calls -------------------------------------------------------------------------------------------------- */

static void quit_all(void)
{
    unsigned i;

    gen = QUIT;
    wake(&gen);
    for (i = 0; i < workers; ++i)
        thrd_join(ids[i], 0);
    workers = 0;
    gen = 0;
}

unsigned gsj_open(unsigned n)
{
    unsigned i;
    int r;

    if (workers)
        return GS_E_STATE;
    if (n > GSJ_WORKERS)
        return GS_E_BADARG;
    ncpus = (uint8_t)os_cpus();
    if (!n) {
        n = ncpus - 1u;
        if (n > GSJ_WORKERS)
            n = GSJ_WORKERS;
    }
    gen = 0;
    for (i = 0; i < n; ++i) {
        r = thrd_create(&ids[i], worker, (void *)(unsigned long)gen);
        if (r != thrd_success) {
            if (!i && r == thrd_error)
                return GS_OK;   /* an OODOS without threads (before 2.17; TH_START E_NOFUNC), or the program's
                                 * threads at their limit already: no worker, every call in turn (oogs issue 31) */
            workers = (uint8_t)i;
            quit_all();
            return r == thrd_nomem ? GS_E_NOMEM : GS_E_FULL;
        }
        workers = (uint8_t)(i + 1u);
    }
    return GS_OK;
}

void gsj_close(void)
{
    if (out)
        gsj_wait((struct gsj_batch *)out);
    if (workers)
        quit_all();
}

unsigned gsj_cpus(void)
{
    return workers && ncpus > 1u ? 2u : 1u;
}

void gsj_begin(struct gsj_batch *g)
{
    struct batch *b = (struct batch *)g;
    unsigned i;

    if (!b || b->len < sizeof (struct gsj_batch))
        return;
    if (b == out)               /* still out (polled by gsj_done, say): waited for first, as gsj_go does (R30-1) */
        gsj_wait(g);
    b->state = ST_BEGUN;
    b->nparts = b->njobs = 0;
    b->left = b->waits = 0;
    for (i = 0; i < GSJ_PARTS / 8u; ++i)
        b->claim[i] = 0;
}

unsigned gsj_add(struct gsj_batch *g, void (*fn)(void *arg, unsigned part), void *arg, unsigned parts)
{
    struct batch *b = (struct batch *)g;
    struct job *j;

    if (!b || b->len < sizeof (struct gsj_batch) || (b->state != ST_BEGUN && b->state != ST_GONE) || !fn || !parts ||
        parts > GSJ_PARTS - b->nparts)
        return GS_E_BADARG;
    if (b->state != ST_BEGUN)
        return GS_E_STATE;
    if (b->njobs == GSJ_JOBS)
        return GS_E_FULL;
    j = &b->job[b->njobs++];
    j->fn = fn;
    j->arg = arg;
    j->first = b->nparts;
    j->parts = (uint8_t)parts;
    b->nparts = (uint8_t)(b->nparts + parts);
    b->left = b->nparts;
    return GS_OK;
}

void gsj_go(struct gsj_batch *g)
{
    struct batch *b = (struct batch *)g;
    uint8_t n;

    if (!b || b->len < sizeof (struct gsj_batch) || b->state != ST_BEGUN || !workers)
        return;
    if (out)
        gsj_wait((struct gsj_batch *)out);
    b->state = ST_GONE;
    out = b;
    cur = b;
    live = 1;
    n = (uint8_t)(gen + 1u);
    gen = n == QUIT ? 0 : n;
    wake(&gen);
}

void gsj_wait(struct gsj_batch *g)
{
    struct batch *b = (struct batch *)g;
    unsigned p, s;
    uint8_t l;

    if (!b || b->len < sizeof (struct gsj_batch))
        return;
    if (b->state == ST_BEGUN) {         /* not gone (no worker): every part here, in order */
        for (p = 0; p < b->nparts; ++p)
            run(b, p);
        b->left = 0;
        b->state = ST_WAITED;
        return;
    }
    if (b->state != ST_GONE)
        return;
    take(b);
    b->waits = 1;
    while ((l = b->left) != 0)
        sleep_while(&b->left, l);
    live = 0;
    for (s = 0; busy; ++s)              /* a worker still looking at the batch: a few instructions */
        if (s >= SPIN) {
            thrd_yield();
            s = 0;
        }
    cur = 0;
    out = 0;
    b->state = ST_WAITED;
}

unsigned gsj_done(const struct gsj_batch *g)
{
    const struct batch *b = (const struct batch *)g;

    if (!b || b->len < sizeof (struct gsj_batch))
        return 0;
    if (b->state == ST_WAITED)
        return 1;
    return b->state == ST_GONE && b->left == 0;
}
