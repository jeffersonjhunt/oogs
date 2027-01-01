/* gs/gsj.h: OOGS's jobs, prefix gsj_: a frame's work split across the OO-2's CPUs. Included by gs.h, and complete
 * alone: gsj_ needs no gs_init and none of GS's state, so a program that calls OODOS itself (and no other part of GS)
 * may include <gs/gsj.h> alone and link only it.
 *
 * A **batch** holds jobs, and a **job** is split into **parts**: fn(arg, part) is called once for each part from 0 to
 * parts - 1. The parts of a batch may run in any order and at once, on any CPU, so none may depend on another:
 * dependent work goes in the next batch. A batch is a local, a static or on the heap.
 *
 *     gsj_open(0);                              (at the start: one worker for each CPU beyond the first)
 *     ... each frame:
 *     struct gsj_batch b = { sizeof b };
 *     gsj_begin(&b);
 *     gsj_add(&b, draw_strip, &view, 8);        (the view in 8 parts: the CPU with the easier side takes more)
 *     gsj_go(&b);                               (the parts may start now, on the other CPU)
 *     gsj_wait(&b);                             (this thread takes parts too, then waits for the rest)
 *     gsd_flip();
 *     ...
 *     gsj_close();                              (at the end: gsj_'s workers joined)
 *
 * **On one CPU the same calls run in turn:** gsj_open starts no thread, gsj_go does nothing, and gsj_wait runs every
 * part in order on its caller. A program has one code path.
 *
 * **How it works.** gsj_open starts its workers by C11's thrd_create (oocc's <threads.h>, over OODOS 2.17's TH_START),
 * joinable, and keeps their IDs. gsj_go publishes the batch and advances an 8-bit generation, and wakes the workers
 * (TH_WAKE); a worker waits on the generation (TH_WAIT) and, woken, takes parts by the card's locked TSB, one bit a
 * part, and finishes each by a locked DEC of the count of parts left. Whoever brings that count to 0 wakes a
 * gsj_wait asleep on it. gsj_close sets the generation to its "quit" value, wakes the workers and joins each by its
 * ID: never TH_JOIN 0, so the game's own threads are neither waited for nor collected. Every value shared between the
 * CPUs is a byte. If the generation wraps round to the value a sleeping worker last saw, that worker misses the batch
 * and the caller of gsj_wait runs its parts: the frame is slower, never stuck.
 *
 * **What a part may call.** A part runs on any thread. Of GS's calls only these are safe in a part ("job-safe"):
 * gsr_cols_at, gsr_col_ref, gsr_run_ref, gst_copy, gsa_pack, and gss_addr of a surface the main thread holds locked;
 * everything else is the main thread's (docs/reference.md marks every call). A part's own code should keep to its own
 * work and make as few OODOS calls as it can: two threads' calls take turns in the kernel. The job-safe calls may make
 * some themselves, correctly: gsr_cols_at's first draw of a new height takes memory (MEM_ALLOC) and may wait for the
 * makers' lock (TH_WAIT). gsj_'s own calls are the main thread's too: a part that calls gsj_begin, gsj_wait or
 * gsj_close on its own batch hangs. Parts draw into memory or into a surface the main thread locked before gsj_go; the
 * main thread uploads, flips and waits.
 *
 * **A part's stack.** A part on a worker runs on the worker's stack, 2 KB of bank 0 (thrd_create's). The worker's
 * own loop takes about 70 bytes of it before a part starts, and GS's deepest path in a part about 250 more: measured
 * on OODOS 2.17 (oogs issue 31, docs/jobs.md) with gsr_cols_at making the heights of the worker's own part, the
 * makers' lock taken with no other thread holding it (so a sleep in its TH_WAIT wasn't measured). A part's own code,
 * its locals and the calls it makes beside GS's, may use up to 1 KB. That leaves over 700 bytes, which is room
 * enough: an interrupt leaves 13 bytes on the worker's stack, and a switch to another thread a few dozen.
 *
 * The errors are gs.h's: GS_E_BADARG (2), GS_E_NOMEM (3), GS_E_FULL (5), GS_E_STATE ($82).
 *
 * Needs OODOS 2.17 (threads) for workers; on an older OODOS gsj_open starts none and every call runs in turn.
 * docs/jobs.md has the costs and the uses.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSJ_H
#define GS_GSJ_H

#include <stdint.h>

#define GSJ_PARTS    64u    /* a batch's parts at most, its jobs' together */
#define GSJ_JOBS     6u     /* a batch's jobs at most */
#define GSJ_WORKERS  7u     /* gsj_open's workers at most: a program has 8 threads, the main one counted */

/* A batch: set len to sizeof (struct gsj_batch) before gsj_begin. The rest is GS's: read none of it. 80 bytes. */
struct gsj_batch {
    uint16_t len;
    uint8_t gs__[78];
};

/* Start the workers: `workers` threads (1 to GSJ_WORKERS), or with 0 one for each CPU beyond the first (OODOS's
 * OS_STATUS). The main thread is not counted: it runs parts too, in gsj_wait. GS_OK with no worker started, every
 * call then run in turn: with 0 on one CPU; and when OODOS refuses the first thread (an OODOS before 2.17, which has
 * no threads; or OODOS refusing one: the program's 8 threads already, or the process table full). Errors:
 * GS_E_BADARG (over GSJ_WORKERS), GS_E_STATE (open already), GS_E_NOMEM (bank 0's pool or the heap short for a
 * thread), GS_E_FULL (a later worker refused, with some started). After an error none is left running. */
unsigned gsj_open(unsigned workers);

/* Every worker gsj_open started told to quit and joined by its ID; the program's other threads are not touched. A
 * batch gone but not waited for is waited for first. Nothing to do if gsj_open wasn't called. */
void gsj_close(void);

/* The CPUs jobs run on: 1, or 2 with a worker started. */
unsigned gsj_cpus(void);

/* An empty batch. b->len must be sizeof (struct gsj_batch); a batch is begun again for each use. A batch still out
 * (gone and not waited for: polled by gsj_done, say) is waited for first, as gsj_go waits for one. */
void gsj_begin(struct gsj_batch *b);

/* A job: fn(arg, part) for each part 0 to parts - 1. Errors: GS_E_BADARG (b not begun, fn 0, parts 0, or the batch's
 * parts over GSJ_PARTS), GS_E_FULL (GSJ_JOBS jobs already), GS_E_STATE (gone already: gsj_go called). */
unsigned gsj_add(struct gsj_batch *b, void (*fn)(void *arg, unsigned part), void *arg, unsigned parts);

/* The parts may start now, on the workers. With no worker it does nothing (gsj_wait runs them). One batch is out at a
 * time: another gone and not waited for is waited for first. A batch gone already, or not begun, is left as it is. */
void gsj_go(struct gsj_batch *b);

/* The caller takes parts until none is left, then waits (asleep, using no CPU) for the last in flight. Returns once
 * every part has finished and no worker still reads the batch: it may then be begun again or let go. A batch not
 * gone yet runs whole on the caller, in order. One waited for already returns at once. */
void gsj_wait(struct gsj_batch *b);

/* 1 once every part has finished, else 0; doesn't wait. With no worker, 0 until gsj_wait has run them. A batch done
 * is still out until gsj_wait (or gsj_begin, or the next gsj_go) has waited for it: a worker may still be reading it,
 * so it is waited for before it is begun again or let go. */
unsigned gsj_done(const struct gsj_batch *b);

#endif
