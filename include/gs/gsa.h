/* gs/gsa.h: OOGS's OO-AP jobs, prefix gsa_: work over many elements sent to the OO-2's math card, the OO-AP, for any
 * game's offload (transforms, lookups, sums, a game's own overlay). Included by gs.h.
 *
 * GS builds on oocc's <ooap.h>, which has the card's calls one for one (OODOS 2.18's group $15 interface 2: the
 * OODOS 2.x Programmer's Guide, chapter 7, "The OO-AP's jobs and direct mode"). A program uses oocc's calls for
 * **vector memory** (ooap_alloc, ooap_free, ooap_write, ooap_read, ooap_fload: a handle is the card's own number,
 * 1-255, and a gsa_opnd names it as it is) and for the **direct mode** (ooap_direct, ooap_prog, ooap_ask). GS adds:
 *
 * - the card opened for jobs beside the program's own scalar maths (gsa_open takes a card the program holds already),
 *   and given back by gs_shutdown;
 * - an overlay loaded by its name from the program's own folder, its bundle (gsa_load: DOOM.APP/WALLS.MC);
 * - a JOB record made from named fields (gsa_pack), not 44 bytes written at offsets;
 * - a batch sent and waited for as gsj_'s are (gsa_go, gsa_done, gsa_wait), whose results are never lost.
 *
 *     gsa_open();                                   (after gs_init, when caps.flags2 has GSC2_APJOB)
 *     ooap_alloc(bytes, &h);  ooap_write(h, 0, data, bytes);
 *     gsa_load("MINE.MC", &why);                    (an overlay of the game's own, if it has one)
 *     struct gsa_job j = { sizeof j };  j.op = OOAP_OP_VADD; ...;  gsa_pack(&j, &recs[0]);
 *     struct gsa_batch b = { sizeof b };  b.n = 1;  b.recs = recs;  b.out.handle = h; ...
 *     ... each frame:
 *     gsa_go(&b);                                   (the card starts)
 *     gsj_go(&cpu);  gsj_wait(&cpu);                (the CPUs do their parts meanwhile: gs/gsj.h)
 *     gsa_wait(&b);                                 (then the card's results: b.status, b.done, b.first, b.index)
 *     gsd_flip();
 *
 * **One batch is out at a time.** OODOS keeps one job or batch sent without waiting for a program, and drops its
 * results, with no error, when the program sends the next one. GS keeps the one that is out: gsa_go and gsa_run wait
 * for it first and write its results into it, so each batch gets its own. So, while a batch is out, a program sends
 * no job of its own by oocc's ooap_job or ooap_batch (gsa_wait first); its vector memory calls are fine.
 *
 * **The main thread's.** Every call here but gsa_pack is the main thread's: OODOS keeps the batch that is out for the
 * program, not for a thread, and a part that waited for the card would hold a CPU for the card's time. gsa_pack is
 * job-safe: it writes only its record (docs/reference.md marks every call).
 *
 * The op numbers, formats, widths, modes and the card's statuses are ooap's host contract's, as <ooap/ooap.h> names
 * them (OOAP_OP_*, OOAP_FMT_*, OOAP_JW_*, OOAP_JM_*, OOAP_JF_*, OOAP_E_*). A job the card refuses, or one that raised
 * an exception, is not an error: the batch's status says what happened. The errors are gs.h's and OODOS's, passed
 * through: GS_E_BADARG, GS_E_NOMEM, GS_E_FULL, GS_E_BUSY, GS_E_IO, GS_E_UNSUPP, GS_E_NODEV, GS_E_NOJOB, GS_E_INIT,
 * GS_E_STATE, and a file's.
 *
 * Needs OODOS 2.18 (group $15's interface 2) and an OO-AP: caps.flags2's GSC2_APJOB.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSA_H
#define GS_GSA_H

#include <stdint.h>

#define GSA_BATCH_MAX 16u   /* a batch's records at most (OODOS's AP_BATCH_MAX) */
#define GSA_RECLEN    44u   /* a JOB record's bytes (the host contract's OOAP_J_LEN) */

/* Take the card for jobs, after gs_init: by oocc's ooap_open (C's mode), or, if the program holds it already (its
 * own ooap_open), as it is: then gsa_close and gs_shutdown leave it held. Errors: GS_E_INIT (no gs_init),
 * GS_E_NODEV (no OO-AP, or one OODOS doesn't drive), GS_E_UNSUPP (an OODOS before 2.18: no GSC2_APJOB), GS_E_STATE
 * (gsa_open already), and ooap_open's: GS_E_BUSY (another program holds it), GS_E_IO (the card failed OODOS's
 * check). */
unsigned gsa_open(void);

/* The batch that is out waited for (its results written into it), and the card given back if gsa_open took it:
 * OODOS frees its handles, its direct-mode programs and its overlay. gs_shutdown calls it. GS_E_STATE: not open. */
unsigned gsa_close(void);

/* An overlay of the card's microcode (a .MC file), by its file name in the program's own folder: its bundle's, when
 * the program is NAME.APP (PROC_PATH's folder: SYSTEM:/Applications/MINE.APP/COMMAND.816 gives
 * SYSTEM:/Applications/MINE.APP/name). The batch that is out is waited for first. By oocc's ooap_ucfload: a
 * refusal puts the card's status in *why's low byte and its reason (OOAP_UR_*) in the high one (why may be 0), and
 * the overlay bank is left empty. From memory or from a file the program opened itself, oocc's ooap_ucload and
 * ooap_ucfload. Errors: GS_E_STATE (not open), GS_E_BADARG (name 0, or the path over 255 characters; a refused
 * overlay, *why saying why), and the file's (GS_E_NOTFOUND: no such file). */
unsigned gsa_load(const char *name, unsigned *why);

/* An operand: a handle (0 for none), its first element, its stride and its row pitch, in elements (the host
 * contract's: first 24 bits, stride signed 16, pitch signed 24). */
struct gsa_opnd {
    uint16_t handle;
    uint32_t first;
    int16_t stride;
    int32_t pitch;
};

/* A job, by its fields: the host contract's JOB record. Set len to sizeof (struct gsa_job). */
struct gsa_job {
    uint16_t len;
    uint8_t op;                 /* the operation: OOAP_OP_*, or an overlay's ($80-$BF) */
    uint8_t flags;              /* OOAP_JF_* */
    uint8_t fmt;                /* the elements' format: OOAP_FMT_* */
    uint8_t scalar;             /* the scalar register, 0-7 */
    uint8_t wa, wb, wd;         /* each operand's element width: OOAP_JW_SLOT, _4, _2, _1 (0-3) */
    uint8_t ma, mb, md;         /* each operand's mode: OOAP_JM_LINEAR, _CIRCULAR, _BITREV (0-3) */
    uint16_t count;             /* elements a row, 1-65,535 */
    uint16_t rows;              /* rows: 0 or 1 for one */
    uint16_t param;             /* the operation's own */
    struct gsa_opnd a, b, d;    /* A, B and the result, D */
};

/* The card's JOB record, as gsa_pack makes it. */
struct gsa_rec {
    uint8_t b[GSA_RECLEN];
};

/* The record for job j into *out. Job-safe: it writes *out alone. GS checks only what the record's fields can hold
 * (the card checks the rest when it runs): GS_E_BADARG for j or out 0, j->len not sizeof (struct gsa_job), a width
 * or a mode over 3, a first element past 24 bits, or a pitch outside a signed 24 bits. */
unsigned gsa_pack(const struct gsa_job *j, struct gsa_rec *out);

/* A transfer beside a batch: `length` bytes between buf and the handle from byte `offset`. Handle 0: none. */
struct gsa_xfer {
    uint16_t handle;
    void *buf;
    uint32_t offset, length;
};

/* A batch: n records (1-GSA_BATCH_MAX) run in order, each seeing the one before; `in` written into the card before
 * them and `out` read from it after the last. One job is a batch of one. Set len to sizeof (struct gsa_batch). The
 * results are filled when it has finished, as OODOS gives them: the card's status (0, an exception OOAP_E_OVF to
 * OOAP_E_OPERR, or a refusal), the elements done, the first exception's element (OOAP_JR_NONE for none), all from the
 * first record whose status isn't 0 (or the last), and index, which record that is (0 on). */
struct gsa_batch {
    uint16_t len;
    uint16_t n;
    const struct gsa_rec *recs;
    struct gsa_xfer in, out;
    uint16_t status, done, first, index;    /* out */
    uint8_t gs__[4];                        /* GS's: whether it is out, and how its last send or wait ended */
};

/* Sent and waited for: the batch that is out waited for first. 0 and the results in *b, or the error: GS_E_STATE
 * (not open), GS_E_BADARG (b 0, its len wrong, n 0 or over GSA_BATCH_MAX, recs 0), and OODOS's (GS_E_IO: the card
 * didn't answer). */
unsigned gsa_run(struct gsa_batch *b);

/* Sent, and back at once: the card runs it while the program goes on. The batch that is out (this one too, if it
 * is) is waited for first, its results written into it. Errors: gsa_run's; after one, b isn't out. */
unsigned gsa_go(struct gsa_batch *b);

/* 1 once b has finished (its results filled in), 0 while the card still runs it; doesn't wait. A batch not out is
 * finished: 1. Its results are written once: gsa_wait, or gsa_done again, gives the same. */
unsigned gsa_done(struct gsa_batch *b);

/* Until b has finished, then 0 and its results in *b, or GS_E_IO when the card stops answering: OODOS waits 10 s at
 * most for a batch, giving the CPU to other programs meanwhile. The same wait is in every call that waits for the
 * batch that is out (gsa_run, gsa_go, gsa_load, gsa_close, gs_shutdown). A batch not out: back at once with what its
 * last send or wait ended with, its results as they were. */
unsigned gsa_wait(struct gsa_batch *b);

#endif
