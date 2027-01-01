# OOGS's tests

The tests run on the emulated OO-2 (ooe-6502), under OODOS: oodos's own test rig (`test/oo2` in oodos) at
`OODOS_PIN` (the Makefile), given this repository's tests by its `OODOS_OUTSIDE` hook, as oobasic's are.

```
sh ci/check.sh test-oo2     # oodos, oocc and the rest fetched at their pins; ooe-6502 at ci/ooe-6502.pin, built
```

or, with checkouts beside this one and an ooe-6502 build of your own (oocs's `tools/ooe-gate.sh [COMMIT]` makes one):

```
make test-oo2 OODOS=<an oodos checkout> OOE_6502_BUILD=<the build>
```

Each test waits for OOGS's card alone: the rig's own cards are not built (the rig's `oo2_progtest` with
`CARDS gs_card`, in [oo2/tests.cmake](oo2/tests.cmake)), and the rig is configured with `OODOS_CPMTOOLS=here`, so
nothing here needs Docker.

`make test-oo2` builds `build/oogs.lib` and `build/oogs-muldiv.lib` (by oocc at `OOCC_PIN` unless `OOCC` names
another), takes oodos at
`OODOS_PIN` by `git archive` from `OODOS` (nothing there changes), and builds the rig with
[oo2/tests.cmake](oo2/tests.cmake): `GST.816`, the test program ([oo2/progs/gst.c](oo2/progs/gst.c)), linked with
the library by the same oocc, on a card with OODOS's shell; then runs `gs_` tests (`ONLY`, ctest's `-R`, picks
others). [oo2/test_core.cpp](oo2/test_core.cpp) types `GST` at the shell with a word for each step and checks what
it says, the frame's pixels, the card's registers and its memory. Every wait is on a condition: a line said, the card
idle, a frame drawn. The cases about bitmap 256 WIDE and BANK surfaces boot the kit with the video card's firmware
1.1 (`oo2/0.15`) as well.

G2's drawing is [oo2/test_draw.cpp](oo2/test_draw.cpp) with `GSG.816` ([oo2/progs/gsg.c](oo2/progs/gsg.c)); G3's
transfers are [oo2/test_xfer.cpp](oo2/test_xfer.cpp) with `GSX.816` ([oo2/progs/gsx.c](oo2/progs/gsx.c)) and the files
[oo2/mkdata.py](oo2/mkdata.py) makes, in `SYSTEM:/GS` on the tests' card. One path is untested: GS's fall back to the
aperture, for good, when a card refuses rectangle transfers (`GS_E_UNSUPP` from `VID_WRITE`). Every kit's video card
has them, firmware 1.0 and 1.1 alike, so the rig can't make the refusal. Its measurement of how a 64 KB surface
reaches the card runs only when asked, and prints the times, checking none of them:

```
OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-ooe-<ci/ooe-6502.pin's first 12>-build/test_gs_xfer
```

G4's sound is [oo2/test_sound.cpp](oo2/test_sound.cpp) with `GSN.816` ([oo2/progs/gsn.c](oo2/progs/gsn.c)), at the
main screen's shell (the card's events come by the input device, which is the main screen's; some steps run in the
polled mode, without it). It listens to the card's output by the test API's taps (each side's loudest sample over so
many frames, and a stream's own frames), reads the card's store, and loads `SYSTEM:/GSNBIG.SMP`, a sample of 144 KB,
and `SYSTEM:/GSNSTRM.RAW`, a stream's file, that [oo2/mkbig.py](oo2/mkbig.py) makes for the card.

G5a's scaled columns are [oo2/test_render.cpp](oo2/test_render.cpp) with `GSR.816` ([oo2/progs/gsr.c](oo2/progs/gsr.c)),
on kit `oo2/0.15` (its back buffer held from a bank's start, its 240 rows across two banks). Both build the scenes of [oo2/progs/gsr_scene.h](oo2/progs/gsr_scene.h):
GSR draws each by `gsr_cols`, into the surface or a frame in memory, and the test draws it again on the host by
`gsr_col_ref`, the library's own `src/gsr_ref.c` built into the test, and compares every byte of the frame. The fixed
scenes include a view in the surface's second bank, horizons off the view's middle, one view drawn by GSR as two
strips (two sets) that the host draws whole, a texture of 80 KB whose columns either side of its bank line are drawn,
and one drawn first with OODOS's memory all taken (`GS_E_NOMEM`, nothing drawn) and again with it given back. Eight of
the scenes are seeded: `GSR_SEED=<n>` (1 if unset) draws others, and a run says the seed it used.

G5b's runs are the same test and program's `GSR runs`, on the scenes of
[oo2/progs/gsr_rscene.h](oo2/progs/gsr_rscene.h), drawn by `gsr_runs` and on the host by `gsr_run_ref`, every byte of
the frame compared and the pixels drawn counted against the rows the runs cover: sprites of several runs a column at
the set's centring, objects standing on a road line (the tall ones split, the rest the plain way), a weapon over a
view in memory, a texture's columns either side of its bank line, a placed set, the surface's second bank, the edges,
runs split at the scaler's rows above and below (in a whole view and a placed set's), runs clipped to rows (a low
wall, a sill, a window, a few rows inside one texel's, and `y0` and `y1` past the view, equal and the wrong way
round), and six seeded scenes (the same `GSR_SEED`, some runs clipped); one draws walls after its runs by the same
scalers, so a patched `RTL` left in would show. The refusals case also runs memory out with a set's blocks full: a
run whose table can't be made, and one whose scaler can't be made either, each after a run drawn. The measurement runs only
when asked, and prints the machine's times and the memory the scalers take, checking none of them:

```
OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-ooe-<ci/ooe-6502.pin's first 12>-build/test_gs_render
```

The fixed point (oogs issue 37) is [oo2/test_fixed.cpp](oo2/test_fixed.cpp) with `GSF.816`
([oo2/progs/gsf.c](oo2/progs/gsf.c)) linked with `oogs.lib` on the rig's kit, and `GSFM.816`, the same built with
`-muldiv` and linked with `oogs-muldiv.lib`, on kit `oo2/0.17`, the first with the NorthBridge's unit. Both take the
pairs of [oo2/progs/gsf_cases.h](oo2/progs/gsf_cases.h), which the test makes the same way: every pair of its edges
(0, the ones, the 16-bit lines, the clamp's lines, the range's ends, each negated), then seeded pairs (`OODOS_SEED`
picks another seed; a quarter of them on the clamp's line), 8 rounds of 1,024, the program holding after each round
until the test has read its arrays and written its go byte. Each answer is checked against id's FixedMul and FixedDiv
computed in the test in 64-bit arithmetic. Its measurement, each call's cycles in each build, runs only when asked:

```
OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-ooe-<ci/ooe-6502.pin's first 12>-build/test_gs_fixed
```

`make test-host`'s segment check ([host/segments.sh](host/segments.sh), below) reads both libraries.

G1's jobs are [oo2/test_jobs.cpp](oo2/test_jobs.cpp) with `GSJ.816` ([oo2/progs/gsj.c](oo2/progs/gsj.c), the
sample) on kit `oo2/0.16`, the dual-816 card, with CPU 1 on and off: the oocs wiki's "OODOS threads and OOGS jobs",
tests 16 to 20. Where a thread must be held, it spins in its own code on a byte the test writes through the
emulator's memory, and the test waits on what the program says, its bytes, or a kernel record's state (asleep on
`WQ_ADDR`). Test 19 holds a part between the walk's two reads of a scaler entry: `GSJH.816` is the same program
linked with `src/gsr_col.s` built with `GSR_HOLD` ([oo2/tests.cmake](oo2/tests.cmake)), which is never in
`oogs.lib`. (oogs issue 31) Two more: a static batch polled with `gsj_done` and begun again at once, its parts each
run once; and `gsj_open(0)` on OODOS 2.16, two CPUs and no thread calls, `GS_OK` with no worker. That one boots
OODOS 2.16's released files, on a card made again: the released card, fetched from the assets site at configure time
by its pin,
[oo2/oodos-2.16-card.pin](oo2/oodos-2.16-card.pin) (its key, the `.img.gz`'s sha256, the image's and its kit, as
oocc's card pins are), its files read out, `GSJ.816` added to its `/System/Commands`, and the card made again with
oodos's `tools/mkcard.py` by [oo2/mkold.py](oo2/mkold.py); it runs on
COM1, since the rig's labels are 2.17's. The sample's speedup on two CPUs, and how deep a part goes in a worker's
2 KB stack, are measurements, printed and checked by nothing:

```
OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-ooe-<ci/ooe-6502.pin's first 12>-build/test_gs_jobs
```

G5d's OO-AP jobs are [oo2/test_ap.cpp](oo2/test_ap.cpp) with `GSA.APP` ([oo2/progs/gsa.c](oo2/progs/gsa.c) as its
`COMMAND.816`, with `EXAMPLE.MC`, ooap's own example overlay as the emulator vendors it at its pin, and `BAD.MC`, the
same with one byte changed by [oo2/mkbad.py](oo2/mkbad.py)), on COM1, the kit booted with the OO-AP fitted (the test
API's `set_ooap`). Every value is compared with a model of the jobs computed in the test: `gs_caps`' `ap_fw` and
`ap_features` against the card's own `DP_FWVER` and `DP_FEATURES`; `GSC2_APJOB` clear and `gsa_open` refused on
OODOS 2.16's card with the card fitted (`GSA.816` added to it) and with no card; one batch's write, two chained
VADDs and its read; the example overlay loaded from the bundle by its name, and `BAD.MC` refused with the card's
status and reason; two batches sent without waiting, each with its own results; `gsa_done` then `gsa_wait`; the card
given back by `gsa_close` and `gs_shutdown` but not when the program holds it itself (GSA holds on a byte the test
writes while the test reads the kernel's holder, `ap_own`); `gsa_wait` on a card held from answering (its `CONTROL`'s
`RUN` cleared through the test API) returning `GS_E_IO` once OODOS's 10 s of the emulated machine run out; and the
refusals. [host/gsa_check.c](host/gsa_check.c)
(in `make test-host`) builds `src/gsa_rec.c` with the host's C compiler and checks every field of `gsa_pack`'s record
against the host contract's offsets, by the names in oocc's vendored `<ooap/ooap.h>`.

`make test-host` (part of `make gate`) also runs [host/segments.sh](host/segments.sh): it takes each object out of
`oogs.lib` with oocc's `ar65` and reads its segment list with `od65`, and fails if one has no code in `LIBCODE2` or any
in another code segment (`LIBCODE`, `CODE`, `CODE2` and on), which would fill OOCLib's or the program's bank unseen.

[host/gsr_check.c](host/gsr_check.c) builds `src/gsr_ref.c` with the host's C
compiler and runs every scaler its maker makes, for every even height to 512 at several view heights, pitches, texture
heights (to 256) and placements, in a model of the 65816's five instructions a scaler has, against `gsr_col_ref` and the pixel rule stated apart
from both. On the machine, `GSR gen` holds the library's maker in assembly to the same bytes as that C one. For G5b it
also makes each height's run table and runs a model of the run walk (entering a scaler at a run's first row's store,
leaving at a patched `RTL` or the scaler's own, and the rows past the scaler's the plain way) at many tops and
texel ranges, each with four row clips, against `gsr_run_ref` and the rule for
runs stated apart, and checks that a post drawn as two runs that meet is the whole post.
