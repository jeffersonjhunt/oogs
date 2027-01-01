# OOGS jobs: a frame's work on both CPUs (`gsj_`)

The OO-2's dual-816 card has two CPUs. OODOS 2.17 runs a program's threads on both; `gsj_` splits a frame's work
across them with a few calls, and runs the same calls in turn on one CPU, so a game has one code path. The design is
the oocs wiki's "OODOS threads and OOGS jobs", section 8 (oogs issue 23, step G1). The calls are declared in
[gs/gsj.h](../include/gs/gsj.h), which says the same beside each.

- [The calls](#the-calls)
- [How a game uses them](#how-a-game-uses-them)
- [What a part may call](#what-a-part-may-call)
- [Drawing a view in parts: gsr_cols_at](#drawing-a-view-in-parts-gsr_cols_at)
- [How it works, and what it costs](#how-it-works-and-what-it-costs)
- [The sample](#the-sample)

## The calls

```c
unsigned gsj_open(unsigned workers);  /* 0: one for each CPU beyond the first. On one CPU, none. */
void     gsj_close(void);             /* gsj_'s own workers told to quit and joined by their IDs */
unsigned gsj_cpus(void);              /* the CPUs the jobs run on: 1 or 2 */

struct gsj_batch { uint16_t len; /* the rest GS's: 80 bytes in all */ };
void     gsj_begin(struct gsj_batch *b);
unsigned gsj_add(struct gsj_batch *b, void (*fn)(void *arg, unsigned part), void *arg, unsigned parts);
void     gsj_go(struct gsj_batch *b);    /* the parts may start now, on the other CPU */
void     gsj_wait(struct gsj_batch *b);  /* the caller runs parts too, then waits for the rest */
unsigned gsj_done(const struct gsj_batch *b);  /* 1 once every part has finished; doesn't wait */
```

- **A batch holds jobs, and a job is split into parts.** `fn(arg, part)` is called once for each part from 0 to
  `parts - 1`. A batch holds at most 64 parts (`GSJ_PARTS`), in at most 6 jobs (`GSJ_JOBS`).
- **The parts may run in any order and at once,** so none may depend on another. Dependent work goes in the next
  batch: batches run one after another, one out at a time.
- **A batch may be a local, a static or on the heap.** Set `len` to `sizeof` it, and begin it again for each use.
  `gsj_wait` returns only once every part has finished and no worker reads the batch, so a local may go after it.
  A batch polled with `gsj_done` is still out until it is waited for: `gsj_begin` on it waits for it first, as
  `gsj_go` waits for the batch before, but a local needs its `gsj_wait` before it goes.
- **On one CPU the same calls run in turn:** `gsj_open` starts no thread, `gsj_go` does nothing, and `gsj_wait` runs
  every part in order on its caller. `gsj_done` is 0 until `gsj_wait` has run the batch.
- **`gsj_` needs no `gs_init` and none of GS's state.** It uses only oocc's `<threads.h>` (C11's threads, oocc 1.15.0
  and later) and OODOS's `TH_WAIT` and `TH_WAKE`, so a program that calls OODOS itself links it alone: include
  `<gs/gsj.h>`.
- **Workers need OODOS 2.17** (threads). On an older OODOS, one CPU or two, `gsj_open` returns `GS_OK` with no
  worker (OODOS refuses the first thread) and every call runs in turn. So it does when OODOS 2.17 refuses the first
  (the program's 8 threads already, or the process table full). Its errors: `GS_E_BADARG` (over `GSJ_WORKERS`),
  `GS_E_STATE` (open already), `GS_E_NOMEM` (bank 0's pool or the heap short for a thread) and `GS_E_FULL` (a later
  worker refused, with some started); after one, no worker is left running.

## How a game uses them

- **A view drawn in parts.** A ray-cast or column-drawn view is split by columns, eight parts rather than two halves,
  so the CPU with the easier side takes more. Each part writes only its own columns, through `gsr_cols_at` (below) or
  its own code.

  ```c
  gsj_open(0);                                /* at the start */
  ...
  struct gsj_batch b = { sizeof b };          /* each frame */
  gss_lock(back, &at);                        /* the main thread locks the surface */
  gsj_begin(&b);
  gsj_add(&b, draw_strip, &view, 8);
  gsj_go(&b);
  gsj_wait(&b);
  gsd_flip();
  ...
  gsj_close();                                /* at the end */
  ```

- **Preparing the next frame while this one is shown.** The game starts a batch of next-frame work (sorting sprites,
  making draw lists, decoding level or sound data, the next tic's logic), calls `gsd_flip`, and waits for the batch
  after the flip. The main thread sleeps in the display's wait while the worker runs. This suits a renderer whose
  shared state makes a column split hard: a front end and a back end.
- **Sound.** GS mixes nothing in software, because the card mixes. A game that mixes, synthesises or decodes its own
  sound runs that as a job.
- **A game's own threads** are its own: `gsj_close` joins only the workers `gsj_open` started, each by its ID, never
  OODOS's `TH_JOIN` 0, so it neither waits for nor collects a music or loader thread the game started, and the game's
  own `thrd_join` of one still gets its code.

### With the OO-AP

On a machine with an OO-AP (caps `GSC2_APJOB`), the card is a third worker: the main thread sends the frame's vector
work to it before the CPUs' parts, and waits for it after them ([ooap.md](ooap.md)). Nothing in `gsj_` changes.

```c
gsa_go(&ap);          /* the card starts */
gsj_go(&cpu);         /* the second CPU takes parts */
gsj_wait(&cpu);       /* this CPU takes parts too */
gsa_wait(&ap);        /* then the card's results */
gsd_flip();
```

## What a part may call

A part runs on any thread. Of GS's calls these are **job-safe**:

| Call | Why it is safe |
|---|---|
| `gsr_cols_at` | it locks no surface and writes no field of the set but its scalers', each made under one lock |
| `gsr_col_ref`, `gsr_run_ref` | plain C on what it is given |
| `gst_copy` | a copy in the program's memory, no OODOS call |
| `gss_addr` of a surface the main thread holds locked | it reads the surface's address and pitch |
| `gsj_cpus` | it reads a byte |
| `gsa_pack` | it writes only its record |
| `gsf_mul`, `gsf_div` | they keep nothing between calls |

**Everything else is the main thread's,** `gsr_cols` and `gsr_runs` among them: they lock surfaces into the aperture
(`gss_lock` keeps plain counts and stamps), keep shared tables, or make OODOS calls whose results GS reads back.
[reference.md](reference.md#which-calls-a-job-may-make) marks every call. **A part's own code** should keep to its
own work and make as few OODOS calls as it can: two threads' calls take turns in the kernel. The job-safe calls may
make some themselves, correctly: `gsr_cols_at`'s first draw of a new height takes memory (`MEM_ALLOC`) and may wait
for the makers' lock (`TH_WAIT`); a game that makes every height at load time never meets either in a part.
**`gsj_`'s own calls are the main thread's too:** a part that calls `gsj_begin`, `gsj_wait` or `gsj_close` on its
own batch hangs.

**A part's stack** is its worker's: 2 KB of bank 0's pool (`thrd_create`'s). Measured on OODOS 2.17 (oogs issue 31,
`test_jobs`'s `worker_stack_measured`, `OODOS_MEASURE=1`): the worker's loop has used 70 bytes when a part starts,
and the deepest a part goes in GS is 320 bytes from the stack's top, which leaves 1,728. What was run: the worker's
one part of the sample's first frame, `gsr_cols_at` making the heights that part meets (the main thread made the
rest), with the makers' lock taken while no other thread held it, so a sleep in its `TH_WAIT` wasn't measured.
**A part's own code may use up to 1 KB** (its locals, and the calls it makes beside GS's). That leaves over 700
bytes, which is room enough: an interrupt leaves 13 bytes on the worker's stack, and a switch to another thread a few
dozen. On the main thread a part runs on the program's own stack.

**The rule for a frame:** parts draw into memory or into a surface the main thread locked before `gsj_go`; the main
thread uploads, flips and waits. `gsd_flip` and `gsd_vsync` sleep on the main thread while a worker keeps running;
`gst_upload` and `gst_download` wait on the main thread, and DMA (the controller's revision 5) runs beside the CPUs,
so a worker drawing into another buffer loses nothing to it.

## Drawing a view in parts: gsr_cols_at

```c
unsigned gsr_cols_at(gsr_set *s, const gsr_tex *t, const struct gsr_col *c, unsigned n,
                     unsigned long addr, unsigned *posts);
```

`gsr_cols` from a job: the same posts, the same pixels, into the view whose top left is at `addr`, the posts drawn in
`*posts`. For a set on a surface, `addr` is the surface's address as the main thread locked it plus the view's
`y0 * pitch + x0`; for a set on a frame in memory, that frame's view, or another frame of the same pitch (a second
buffer). [rendering.md](rendering.md#from-a-job-gsr_cols_at) has the rest.

- **A height not made yet** is made under one lock (`gs__mklk`, a C11 mutex: no OODOS call unless another thread
  holds it), and the maker looks at the entry again under it, so two parts that meet a new height together make its
  scaler once.
- **The walk reads a scaler entry's bank first,** and its address only once the bank isn't 0; the maker writes the
  bank last, and each CPU's writes land in order on the card's one store. A part on the other CPU never enters a
  half-made scaler.
- A game that makes every height at load time (rendering.md's advice) never takes the lock.

## How it works, and what it costs

- **The workers** are C11 threads (`thrd_create`), joinable, their IDs kept. Each sleeps in `TH_WAIT` on an 8-bit
  generation while it is the value it last saw.
- **`gsj_go`** publishes the batch and advances the generation, and wakes the workers (`TH_WAKE`).
- **The parts are claimed** a bit each by the card's locked `TSB`, so one thread takes each, and **finished** by a
  locked `DEC` of the count left: whoever brings it to 0 wakes a `gsj_wait` asleep on it. `gsj_wait` takes parts
  itself until none are left, then sleeps until the last in flight is done, then waits for any worker still looking
  at the batch (a few instructions).
- **Every value shared between the CPUs is a byte,** since a plain 16-bit store can be read half-written. If the
  generation wraps round to the value a sleeping worker last saw, that worker misses the batch and `gsj_wait`'s
  caller runs its parts: the frame is slower, never stuck.
- **`gsj_close`** sets the generation to its "quit" value, wakes the workers and joins each by its ID.
- **The costs** (the design's figures, emulated cycles, not measured here): a batch's sync is about 20 cycles when
  neither side sleeps, and at worst about 5,000 (0.5 ms) when both do, a wake of a thread asleep on the other CPU being
  about 1,700. A worker's stack is 2 KB of bank 0's pool (`thrd_create`'s): [what a part may use](#what-a-part-may-call).
- **The speedup** is the design's: about 1.8 times for a view's columns at E7's emulated 1.85 for two CPUs, less
  for a whole frame by the share that doesn't split. The sample below measures this library's.

## The sample

[test/oo2/progs/gsj.c](../test/oo2/progs/gsj.c), `GSJ.816` on the tests' card: a 160 x 100 view of the back buffer,
30 frames of 160 posts drawn in 8 parts by `gsr_cols_at`, each frame summed; the same sums on one CPU and two
(`GSJ view`). `GSJ speed` draws the frames by the main thread alone and by the jobs and says the milliseconds of each;
its test is a measurement (`OODOS_MEASURE=1`, [test/README.md](../test/README.md)), its figures reported on the wiki's
"BENCH figures", never pinned.
