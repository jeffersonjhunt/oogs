# OOGS and the OO-AP: jobs over many elements (`gsa_`)

The OO-AP is the OO-2's math card. Beside its scalar unit (one number at a time, which oocc's `<ooap.h>` drives for
C's arithmetic), it runs **jobs**: one operation over many elements of its 1 MB of vector memory, sent through its
command ring. OODOS 2.18 gives a program the jobs (group `$15`'s interface 2: the OODOS 2.x Programmer's Guide,
chapter 7, "The OO-AP's jobs and direct mode"), and oocc's `<ooap.h>` has a C call for each of OODOS's. `gsa_` is what
OOGS adds over them for any game that gives work to the card: transforms, table lookups, sums and searches, or an
overlay of its own microcode. The design is oogs issue 17 (step G5d of the oocs wiki's "oogs-g5-plan"). The calls are
declared in [gs/gsa.h](../include/gs/gsa.h), which says the same beside each.

- [What is OOGS's and what is oocc's](#what-is-oogss-and-what-is-ooccs)
- [The calls](#the-calls)
- [A frame with the card and both CPUs](#a-frame-with-the-card-and-both-cpus)
- [One batch out at a time](#one-batch-out-at-a-time)
- [Which thread](#which-thread)
- [The tests](#the-tests)

## What is OOGS's and what is oocc's

| What | Whose | Calls |
|---|---|---|
| The card opened for jobs, and given back at `gs_shutdown` | OOGS | `gsa_open`, `gsa_close` |
| An overlay by its name from the program's own bundle | OOGS | `gsa_load` |
| A JOB record from named fields | OOGS | `gsa_pack` |
| Batches sent, polled and waited for, their results never lost | OOGS | `gsa_run`, `gsa_go`, `gsa_done`, `gsa_wait` |
| Vector memory: handles, writes and reads by DMA, a file straight into a handle | oocc | `ooap_alloc`, `ooap_free`, `ooap_write`, `ooap_read`, `ooap_fload` |
| An overlay from memory, or from a file the program opened | oocc | `ooap_ucload`, `ooap_ucfload` |
| The direct mode: the vector registers, prepared programs, a question asked | oocc | `ooap_direct`, `ooap_prog`, `ooap_progfree`, `ooap_ask` |
| The scalar unit: C's arithmetic on the card | oocc | `ooap_open`, `ooap_add` and the rest |

A handle is the card's own number for a block of its memory (1-255), and a job's operand names it as it is, so a
program takes its handles from `ooap_alloc` and puts them in a `gsa_opnd`. The op numbers, formats, widths and modes,
and the card's statuses, are ooap's host contract's, named by `<ooap/ooap.h>` (`OOAP_OP_VADD`, `OOAP_FMT_INT32`,
`OOAP_JW_4`, `OOAP_E_OVF`...), which `<ooap.h>` includes.

## The calls

```c
unsigned gsa_open(void);                     /* after gs_init: caps.flags2's GSC2_APJOB (OODOS 2.18 and a card) */
unsigned gsa_close(void);                    /* the batch out waited for; the card given back if gsa_open took it */
unsigned gsa_load(const char *name, unsigned *why);   /* NAME.APP/name; *why: the card's status, reason << 8 */
unsigned gsa_pack(const struct gsa_job *j, struct gsa_rec *out);  /* the 44-byte JOB record */
unsigned gsa_run(struct gsa_batch *b);       /* sent and waited for */
unsigned gsa_go(struct gsa_batch *b);        /* sent; back at once */
unsigned gsa_done(struct gsa_batch *b);      /* 1 once finished, 0 while it runs */
unsigned gsa_wait(struct gsa_batch *b);      /* until finished */
```

- **`gsa_open`** takes the card by oocc's `ooap_open` (C's mode). A program that took it already for its own
  arithmetic (`ooap_open` first) is the holder: `gsa_open` uses it as it is, and `gsa_close` and `gs_shutdown` leave
  it held for the program's own `ooap_close`. With no card, `GS_E_NODEV`; on an OODOS before 2.18, `GS_E_UNSUPP`.
- **`gsa_load`** finds the program's own folder by `PROC_PATH` (a bundle's is its `COMMAND.816`'s, so
  `SYSTEM:/Applications/MINE.APP/COMMAND.816` gives `SYSTEM:/Applications/MINE.APP/`), opens `name` there and loads it
  by `ooap_ucfload`, the file's bytes going straight to the card. An overlay the card refuses is `GS_E_BADARG` with
  the card's status in `*why`'s low byte and its reason (`OOAP_UR_*`: 5 is the CRC) in the high one; the overlay bank is
  then empty, so its operations answer `OOAP_E_NOUCODE`, never the old overlay's. One overlay is on the card at a time.
- **`gsa_pack`** checks only what the record's fields can hold (a width or mode past 2 bits, a first element past 24
  bits, a pitch outside a signed 24 bits); the card checks the rest when the job runs, and says so in the status.
- **A batch** is 1-16 records run in order, each seeing the one before, with a write into the card before them and a
  read after the last (handle 0: none). One job is a batch of one. Its results are OODOS's: the status (0, an
  exception, or the card's refusal), the elements done, the first exception's element (`OOAP_JR_NONE`, `$FFFF`, for
  none), and which record they are from. A job the card refuses is not an error: the call returns 0 and the status
  says why.
- **`gsa_wait` waits in OODOS.** If a poll finds the batch still running, GS makes one holder call that isn't a job's
  (`ooap_free(0)`, which OODOS refuses and which changes nothing): OODOS settles the running batch before any such
  call, waiting 10 s at most and giving the CPU to other programs meanwhile, and the next poll takes its results. A
  card that stops answering gives `GS_E_IO`, never a wait for ever (the review of oogs pull request 39). A frame loop
  that does its CPU work first, as below, waits little.

## A frame with the card and both CPUs

The card is a third worker beside `gsj_`'s two CPUs ([jobs.md](jobs.md)): the frame's vector work goes to the card,
the rest is split between the CPUs, and the main thread waits for both before it flips.

```c
gsa_go(&ap);          /* the card starts the frame's vector work */
gsj_go(&cpu);         /* the second CPU takes parts */
gsj_wait(&cpu);       /* this CPU takes parts too */
gsa_wait(&ap);        /* then the card's results */
gsd_flip();
```

A game with no card (no `GSC2_APJOB`) does the same work in a part instead, and keeps one frame loop.

## One batch out at a time

OODOS keeps one job or batch sent without waiting (`gsa_go`) for a program, and drops its results, with no error, when
the program sends another. OOGS keeps the batch that is out: `gsa_go`, `gsa_run`, `gsa_load` and `gsa_close` first wait
for it and write its results into it, so two batches sent one after the other each get their own. For the same
reason, while a batch is out the program sends no job by oocc's `ooap_job` or `ooap_batch` (call `gsa_wait` first).
oocc's vector memory calls are fine meanwhile.

## Which thread

`gsa_pack` is job-safe: it writes only its record, so a part may build records. Every other `gsa_` call is the main
thread's: OODOS keeps the batch that is out for the program, not for a thread, so a part's send could take the main
thread's results; and a part that waited for the card would hold a CPU for the card's time. oocc's own calls take the
card's lock, so they are safe from any thread ([reference.md](reference.md#which-calls-a-job-may-make)).

## The tests

[test/oo2/test_ap.cpp](../test/oo2/test_ap.cpp) with `GSA.APP` ([test/oo2/progs/gsa.c](../test/oo2/progs/gsa.c)), on
the kit with the OO-AP fitted, and the host check [test/host/gsa_check.c](../test/host/gsa_check.c). The overlay they
load is ooap's own example, `EXAMPLE.MC` (ooap issue 29: `$80` BSEARCH, `$81` IADD), the emulator's copy at its
pin, in `GSA.APP` beside the program; no game's microcode is in OOGS. [test/README.md](../test/README.md) lists what
each case checks.
