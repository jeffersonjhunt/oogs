# OOGS's tests

The tests run on the emulated OO-2 (ooe-6502), under OODOS: oodos's own test rig (`test/oo2` in oodos) at
`OODOS_PIN` (the Makefile), given this repository's tests by its `OODOS_OUTSIDE` hook, as oobasic's are.

```
eval "$(<oocs>/tools/ooe-gate.sh | tail -1)"; export EMU OOE_6502_BUILD     # an ooe-6502 build of its main
make test-oo2 OODOS=<an oodos checkout> OOE_6502_BUILD=$OOE_6502_BUILD
```

`make test-oo2` builds `build/oogs.lib` (by oocc at `OOCC_PIN`, 1.11.0, unless `OOCC` names another), takes oodos at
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
OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-build/test_gs_xfer
```

G4's sound is [oo2/test_sound.cpp](oo2/test_sound.cpp) with `GSN.816` ([oo2/progs/gsn.c](oo2/progs/gsn.c)), at the
main screen's shell (the card's events come by the input device, which is the main screen's; some steps run in the
polled mode, without it). It listens to the card's output by the test API's taps (each side's loudest sample over so
many frames, and a stream's own frames), reads the card's store, and loads `SYSTEM:/GSNBIG.SMP`, a sample of 144 KB,
and `SYSTEM:/GSNSTRM.RAW`, a stream's file, that [oo2/mkbig.py](oo2/mkbig.py) makes for the card.
