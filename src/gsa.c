/* gsa.c: OOGS's OO-AP jobs (gs/gsa.h): the card opened beside the program's own scalar maths, an overlay from the
 * program's own folder, and batches sent and waited for, the one that is out kept so its results are never lost. By
 * oocc's <ooap.h> (its calls take the card's lock); OODOS's AP_INFO and PROC_PATH by <oodos.h>.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <fcntl.h>
#include <unistd.h>
#include <ooap.h>
#include "gs_int.h"

#define GS__PROC_PATH  0x040Fu
#define GS__APF_MINE   0x0004u
#define GS__PATH       256u

/* A batch's private bytes (gs__[4]): whether it is out, and how its last send or wait ended. */
struct gsa__priv {
    uint8_t out, pad;
    uint16_t err;
};
#define PRIV(b) ((struct gsa__priv *)(void *)(b)->gs__)

static uint8_t opened;          /* gsa_open has been called */
static uint8_t took;            /* and took the card (the program didn't hold it) */
static struct gsa_batch *out;   /* the batch that is out, or 0 */

static struct {                 /* AP_INFO, as far as its flags */
    uint16_t len, flags;
} info;

static struct {                 /* PROC_PATH's block */
    uint16_t len, cap;
    char *buf;
    uint16_t id;
} pp;
static char path[GS__PATH];

/* Its results, from OODOS's, into b; b no longer out. */
static void finished(struct gsa_batch *b, unsigned e, const struct ooap_result *r)
{
    if (!e) {
        b->status = (uint16_t)r->status;
        b->done = (uint16_t)r->done;
        b->first = (uint16_t)r->first;
        b->index = (uint16_t)r->index;
    }
    PRIV(b)->err = (uint16_t)e;
    PRIV(b)->out = 0;
    if (out == b)
        out = 0;
}

/* One poll of the batch that is out: 1 once it has finished (its results written), 0 while it runs. */
static unsigned poll_out(void)
{
    struct ooap_result r;
    unsigned e;

    e = ooap_batch(0, 0, 0, 0, OOAP_POLL, &r);
    if (!e && r.running)
        return 0;
    finished(out, e, &r);
    return 1;
}

/* The batch that is out, waited for. OODOS's poll has no time limit, so a wait isn't polls: a batch still running is
 * settled by one holder call that isn't AP_JOB's or AP_BATCH's (the guide, chapter 3, AP_JOB: "any call but a poll"
 * waits for it first; ooap.s's ap_call runs ap_settle for every call from AP_ALLOC but those two), here AP_FREE of
 * handle 0, which then refuses (E_BADARG) and changes nothing. ap_settle waits AP_SECS (10 s) at most, giving the CPU
 * up meanwhile, and keeps the results for the poll, or on a card that stops answering the status DP_TIMEOUT and the
 * error E_IO; the poll after it takes them. */
static void drain(void)
{
    while (out && !poll_out())
        ooap_free(0);
}

static void shut(void)
{
    gsa_close();
}

unsigned gsa_open(void)
{
    unsigned e;

    if (!gs__inited)
        return GS_E_INIT;
    if (opened)
        return GS_E_STATE;
    if (!(gs__caps.flags & GSC_OOAP))
        return GS_E_NODEV;
    if (!(gs__caps.flags2 & GSC2_APJOB))
        return GS_E_UNSUPP;
    info.len = sizeof info;
    if (!oodos_callp(GS__AP_INFO, &info) && (info.flags & GS__APF_MINE))
        took = 0;
    else {
        e = ooap_open();
        if (e)
            return e;
        took = 1;
    }
    opened = 1;
    out = 0;
    gs__hooks.ap_shutdown = shut;
    return GS_OK;
}

unsigned gsa_close(void)
{
    unsigned e = GS_OK;

    if (!opened)
        return GS_E_STATE;
    drain();
    if (took)
        e = ooap_close();
    opened = took = 0;
    gs__hooks.ap_shutdown = 0;
    return e;
}

unsigned gsa_load(const char *name, unsigned *why)
{
    unsigned e, n, i, cut;
    int fd;

    if (why)
        *why = 0;
    if (!opened)
        return GS_E_STATE;
    if (!name)
        return GS_E_BADARG;
    drain();
    pp.len = sizeof pp;
    pp.cap = GS__PATH;
    pp.buf = path;
    pp.id = 0;
    e = oodos_callp(GS__PROC_PATH, &pp);
    if (e)
        return e;
    n = oodos_a;
    cut = 0;                    /* past the last '/': the folder's end */
    for (i = 0; i < n; ++i)
        if (path[i] == '/')
            cut = i + 1;
    for (i = 0; name[i]; ++i)
        if (cut + i >= GS__PATH - 1)
            return GS_E_BADARG;
        else
            path[cut + i] = name[i];
    path[cut + i] = 0;
    fd = open(path, O_RDONLY);
    if (fd < 0)
        return GS_E_NOTFOUND;
    e = ooap_ucfload(fd, 0, why);
    close(fd);
    return e;
}

static unsigned bad(const struct gsa_batch *b)
{
    return !b || b->len != sizeof *b || !b->n || b->n > GSA_BATCH_MAX || !b->recs;
}

static void side(struct ooap_xfer *x, const struct gsa_xfer *g)
{
    x->handle = g->handle;
    x->buf = g->buf;
    x->offset = g->offset;
    x->length = g->length;
}

/* b sent, waited for or not. */
static unsigned send(struct gsa_batch *b, unsigned flags)
{
    struct ooap_xfer in, o;
    struct ooap_result r;
    unsigned e;

    if (!opened)
        return GS_E_STATE;
    if (bad(b))
        return GS_E_BADARG;
    drain();                    /* the one out first: OODOS would drop its results at this send */
    side(&in, &b->in);
    side(&o, &b->out);
    e = ooap_batch(b->recs, b->n, &in, &o, flags, &r);
    if (flags == OOAP_NOWAIT && !e) {
        PRIV(b)->out = 1;
        PRIV(b)->err = 0;
        out = b;
        return GS_OK;
    }
    finished(b, e, &r);
    return e;
}

unsigned gsa_run(struct gsa_batch *b)
{
    return send(b, OOAP_WAIT);
}

unsigned gsa_go(struct gsa_batch *b)
{
    return send(b, OOAP_NOWAIT);
}

unsigned gsa_done(struct gsa_batch *b)
{
    if (!b || !PRIV(b)->out || out != b)
        return 1;
    return poll_out();
}

unsigned gsa_wait(struct gsa_batch *b)
{
    if (!b)
        return GS_E_BADARG;
    if (PRIV(b)->out && out == b)
        drain();
    return PRIV(b)->err;
}
