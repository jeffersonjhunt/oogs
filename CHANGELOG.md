# Changelog

## Unreleased

- **The OO-AP's jobs** (oogs#17, step G5d of the oocs wiki's "oogs-g5-plan", for any game's offload;
  [docs/ooap.md](docs/ooap.md)), on OODOS 2.18's group `$15` interface 2 and oocc's `<ooap.h>` (oocc#294), which
  keeps vector memory and the direct mode:
  - **`gsa_`** (`gs/gsa.h`): `gsa_open` and `gsa_close` (the card taken by `ooap_open`, or used as it is when the
    program holds it already, and then left held; `gs_shutdown` gives back only what `gsa_open` took); `gsa_load`,
    an overlay by its name from the program's own folder, its bundle (`PROC_PATH`'s); `gsa_pack`, the card's 44-byte
    JOB record from named fields; and batches, `gsa_run`, `gsa_go`, `gsa_done` and `gsa_wait`, the one batch that is
    out kept by GS so its results are never lost when the next is sent (OODOS drops them then). `gsa_pack` is
    job-safe; every other `gsa_` call is the main thread's. A wait for the batch out is OODOS's settle (one holder
    call that isn't a job's, `ooap_free(0)`, then a poll), 10 s at most: a card that stops answering gives `GS_E_IO`,
    never a poll for ever (the review of pull request 39).
  - **Caps:** `GSC2_APJOB` is set with an OO-AP OODOS drives and group `$15`'s interface 2. `GS_E_NOJOB` (`$1B`).
  - **Tests:** `gs_ap` (test/oo2/test_ap.cpp, `GSA.APP` with ooap's example overlay, on the kit with the OO-AP fitted,
    and OODOS 2.16's card), the R14-7 check of `ap_fw` and `ap_features` with a card fitted among them; and
    `test/host/gsa_check.c`, `gsa_pack`'s record against the host contract's offsets.
  - **The pins:** `OODOS_PIN` oodos `main` ee5c080b (group `$15`'s interface 2, oodos#272); `OOCC_PIN` oocc 1.17.0
    (the tag `oocc-1.17.0`: `-muldiv`, oocc#293, and oocc#294's `<ooap.h>`), GS's minimum OOCC now. `test_jobs`'
    `WQ_ADDR` is 26 from OODOS 2.18, whose OO-AP lock (`WQ_AP`) comes before it. AGENTS.md: GS calls OODOS through
    `<oodos.h>` and `<ooap.h>`.

- **G1's review follow-ups** (oogs#31):
  - **`gsj_begin` on a batch still out waits for it first,** as `gsj_go` does: a static batch polled with `gsj_done`
    and begun again ran its parts twice and left its count at 255, so the next `gsj_wait` slept for ever.
  - **`gsj_open` on an OODOS without threads** (before 2.17), on two CPUs, returns `GS_OK` with no worker, as on one
    CPU: it returned `GS_E_FULL`. `GS_E_FULL` is now listed, for a later worker refused.
  - **The makers' scaler entry** is written through a `volatile` pointer, so the bank is stored last whatever the
    compiler does.
  - **A part's stack** measured: the worker's loop and GS's deepest path take 320 bytes of a worker's 2 KB; a part's
    own code may use up to 1 KB (gs/gsj.h, docs/jobs.md).
  - **What a part may call:** the job-safe calls may make OODOS calls themselves (`gsr_cols_at`'s `MEM_ALLOC` and
    `TH_WAIT` for a new height); the docs no longer say a part makes none.

- **Fixed point: 16.16 multiply and divide for any game** (oogs#37, the oocs wiki's "NorthBridge multiply and
  divide", step 5; [docs/reference.md](docs/reference.md#fixed-point-gsf_)):
  - **`gsf_`** (`gs/gsf.h`, complete alone): `gsf_mul` and `gsf_div`, whose answers are id Software's FixedMul's and
    FixedDiv's bit for bit, FixedDiv's clamp included; where id's FixedDiv has no answer (`a` the most negative, the
    quotient outside 32 bits or `b` 0), the clamp's. Both job-safe.
  - **Two libraries:** `build/oogs.lib` by oocc's runtime helpers, which never touches the NorthBridge's unit; and
    `build/oogs-muldiv.lib`, every module built with `cl65 -muldiv`, with `gsf_` in assembly on the unit
    (`src/gsf_md.s`), for a program built with `-muldiv`; it forces in `__oocc_muldiv`, so it links only so.
    `make test-host` checks both libraries' segments.
  - **Tests:** `gs_fixed` (test/oo2/test_fixed.cpp, `GSF.816` with oogs.lib on the rig's kit and `GSFM.816` built with
    `-muldiv` with oogs-muldiv.lib on kit oo2/0.17): every pair of 35 edges and seeded pairs, 8,192 in each build,
    against FixedMul and FixedDiv computed in the test in 64-bit arithmetic. Its measurement: about 1,560 and 2,900
    cycles a call by the helpers, 60 and 180 on the unit (reported, not pinned).
  - **Needs oocc 1.17.0** (`oocc-1.17.0`, its `-muldiv`, oocc#293), GS's minimum and `OOCC_PIN` since G5d.

- **Jobs: a frame's work on both CPUs** (oogs#23, step G1 of the oocs wiki's "OODOS threads and OOGS jobs", on
  OODOS 2.17's threads; [docs/jobs.md](docs/jobs.md)):
  - **`gsj_`** (`gs/gsj.h`): a batch of jobs, each split into parts that run on the workers and on the caller of
    `gsj_wait`; `gsj_open` starts one worker for each CPU beyond the first (C11 threads, joinable, their IDs kept),
    and `gsj_close` tells them to quit and joins each by its ID, never `TH_JOIN` 0, so the game's own threads are
    left alone. Every value the CPUs share is a byte: parts claimed by the card's locked `TSB`, finished by a locked
    `DEC`, workers asleep in `TH_WAIT` on a generation. On one CPU the same calls run every part in turn. It needs
    no `gs_init`, so a program that calls OODOS itself links it alone.
  - **`gsr_cols_at`**: `gsr_cols` from a job, into the view at an address, with no surface locked and no field of the
    set written but its scalers'. A new height is made under one lock (`gs__mklk`), the entry looked at again under
    it; the walk (and `gsr_runs`') reads a scaler entry's bank first and its address only once the bank isn't 0.
  - **The reference marks every call** "job-safe" or "main thread" ([docs/reference.md](docs/reference.md)).
  - **The sample**, `GSJ.816` (test/oo2/progs/gsj.c): a view in 8 parts, the same frames on one CPU and two, and its
    speedup measured (1.72 times on the emulated card, reported, not pinned).
  - **The pins:** oocc 1.15.0 (its `<threads.h>`: GS's minimum now) and OODOS 2.17 (`oodos-2.17`), whose rig boots kit
    oo2/0.16, the dual-816 card.
- **`gsr_cols` reads the texture's bank once a call** (oogs#19, part of G5): the walk copies the job's texture
  fields (the texture's address, the last column's address and banklim) to words of its own on the stack at the
  start, and reads each post's `tex` once: two long loads a post for the texture, where there were nine. What is
  drawn is the same. `gsr_runs`' walk copied its fields already.
- **`OODOS_PIN` at oodos's rig without Docker** (oogs#26): oodos e39b9b59, whose rig asks for no Docker under
  `OODOS_CPMTOOLS=here` and whose `oo2_progtest` takes `CARDS`. OOGS's tests are the rig's `oo2_progtest` with
  `CARDS gs_card`, no longer a copy of it, and the Makefile's `DOCKER` stand-in is gone. The rig's build folder
  carries the emulator's pin too, so a move of `ci/ooe-6502.pin` at a desk starts from a new folder. AGENTS.md:
  a change to the library, a pin or the gate's files gets the whole gate.
- **The gate runs on the fleet's Actions runner** (oogs#24): the gate of record is a run of `sh ci/check.sh` there,
  in OOGS's own builder image (`tools/builder/`, `.gitea/workflows/gate.yaml`: the sdlc gate scaffold's).
  `ci/check.sh` is `make gate`, or the parts named (`build`, `test-host`, `test-oo2`; another name is refused), with
  oodos, oocc and what oodos's rig is built from fetched at their pins, and the emulator, ooe-6502, pinned in
  `ci/ooe-6502.pin` and built there: nothing from checkouts beside this one, nor from oocs's tools. OOGS's tests on
  the OO-2 wait for their own card alone, no longer for all of the rig's cards, so they need no Docker.
- **OOGS's code in `LIBCODE2`** (oogs#21), the second library bank, not in `LIBCODE` beside OOCC's C library: a
  program has a bank for OOCLib and a bank for OOGS, and neither crowds the other. Every call across them was long
  already (`JSL`/`RTL`), so no call changed. A program linking OOGS has one fewer `CODE` segment, `CODE` to `CODE13`
  ([docs/reference.md](docs/reference.md)). `make test-host` checks every object's code is in `LIBCODE2`
  (test/host/segments.sh).
- **G5b, runs** (oogs#15, part of G5, oogs#13), by OOCC's calling convention, on OODOS 2.14 and the OO-2's card as
  they are ([docs/rendering.md](docs/rendering.md#runs-sprites-overlays-anything-see-through)):
  - **for anything see-through drawn by columns:** `gsr_runs` draws a list of runs, each texels `t0` to `t1 - 1` of
    a texture column scaled as the whole post of height `h` would be, every other pixel left as it was: sprites (a
    run for each opaque span of a column, several a column), a weapon or cockpit over the view, any overlay;
  - **placed per run:** each run carries its own signed top row, so an object standing on a road line, on a moving
    horizon or anywhere on screen is drawn; `GSR_TOP_SET` centres it as the set's walls are;
  - **clipped per run:** each run carries the view's rows it may write, `y0` to `y1 - 1` (taken to the view), for a
    sprite behind a low wall, over a sill or through a window;
  - **`struct gsr_run`**, 20 bytes: a `gsr_col` (`x`, `w`, `h`, `tex`), then `t0`, `t1`, `top`, `y0`, `y1`; no
    `len`, as a list's element; `gsr_run_ref`, the rule for runs in C;
  - **through G5a's scalers:** entered at the run's first row's store, left at an `RTL` written over the row after
    its last and put back, the stores moved to the run's rows by the bank register and X; still one scaler a height
    a set, and nothing added to `gsr_cols`. A run whose rows go past the scaler's (a tall post placed off the set's
    centring) draws those the scaler has through it and only the rest the plain way, a row at a time;
  - **run tables:** made the first time a run of a height is drawn, in the set's blocks, 10 + 2 (texh + 1) + h +
    2 (rows + 1) bytes each (184,744 bytes for every even height at 320 x 200, `hmax` 512, `texh` 64, beside the
    scalers' 160,226); `gsr_info` grows by `tables` and `table_bytes`;
  - **no transparent texel value:** see-through is done by runs, which cost once a span, not a test a pixel;
  - **measured:** 320 runs of h 128 in 66.4 ms (2,122 cycles a run, some 600 more than a post); 20 sprites of 64
    columns at h 128, two runs a column, 348 ms; one object of 60 columns at h 400 placed off the centring, 29.3 ms;
    the plain way some 50 cycles a pixel;
  - **tests:** the host check makes every height's run table and runs a model of the run walk at many tops and texel
    ranges, each with four row clips, split or not, against `gsr_run_ref` and the rule for runs stated apart; on the
    emulated OO-2, 16 run scenes in both targets compared byte for byte with the host's (6 seeded; split runs above
    and below in a whole view and a placed set; clips by a low wall, a sill, a window and inside one texel), walls
    drawn after runs by the same scalers, the refusals, and memory run out with a set's blocks full.

- **G5a, scaled columns in software** (oogs#14, part of G5, oogs#13), every call by OOCC's calling convention, OOCC
  1.11.0 or later, on OODOS 2.14 and the OO-2's card as they are ([docs/rendering.md](docs/rendering.md)):
  - **for any ray-cast, 2.5D or sprite-scaling game:** a post is side-by-side screen columns of one texture column,
    scaled to a height and centred on one row (the view's middle, or the set's placement); `gsr_cols` draws a whole frame's list of them in one call, walked in
    assembly, so no call is paid a column. Posts may hang off either edge (`x` may be negative); a later post draws over
    an earlier;
  - **sets and textures:** `gsr_open` and `gsr_close` (a set of scalers for a view: its target, its size the clip,
    `hmax`, `texh` and its placement), `gsr_info` (the heights made, the memory held, and the posts the last
    `gsr_cols` drew, so a game knows where a refused list stopped), `gsr_tex_open` and `gsr_tex_close` (texels across
    as many banks as they take, a column named by its 24-bit offset, each column within one bank);
  - **the placement:** a set's `rule` and `row0` centre its posts on a horizon off the view's middle, or draw one view
    as strips (a set a strip, the same posts) that together are the whole view, at no cost a column; 0 and 0 the
    view's middle;
  - **the pixel rule** stated in the guide and in `gsr_col_ref`, plain C, the tests' oracle and the card's: top
    `(rule - h) / 2 - row0` toward zero (`(vh - h) / 2` unplaced), row `r` texel `(texh·r + texh - 1) / h`, the view's rows alone; `gsr_cols` takes `h` to
    an even height (0 as 2, over `hmax` as `hmax`). **Texture columns of 1-256 texels** (`texh`, the set's), not only 64;
  - **two targets:** a `GSS_BANK` `GS_I8` surface (the back buffer), locked by GS for the call, or a frame in the
    program's memory at any pitch, sent after by `gst_upload`; each view within one bank, a surface's view in any of
    its banks (the second of a 320 × 240 back buffer, say);
  - **the scalers:** straight code for each even height, made by an assembly maker the first time a post that draws
    at that height comes (2.9 ms each, on average), in OODOS's memory (`MEM_ALLOC`), each whole in one bank;
    `gsr_close` and `gs_shutdown` give it all back. Every height to 512 at a 320 × 200 view: 160,226 bytes of code,
    193,536 held;
  - **measured:** a full 320-wide view of walls at mid distance (height 128) in 47.6 ms, 1,521 cycles a column; far
    (24) 700, close (400) 1,627; a frame in memory as fast, and 3.9 ms more to send it by DMA;
  - `gsr_path` (`GSR_AUTO`, `GSR_SOFT`, `GSR_CARD`): no card path yet, `GSR_CARD` is `GS_E_UNSUPP`;
  - **the caps grow at their end:** `flags2`, `vid_features2` (the video card's `DP_FEATURES` bytes 3 and 4),
    `ap_fw`, `ap_features`; `GSC2_SCOL` (the card's scaled-column command) and `GSC2_APJOB` (OODOS's OO-AP jobs)
    defined and 0 until a card and OODOS have them. Nothing before them moved;
  - **tests:** `make test-host`, in `make gate`: every scaler for every even height to 512, run in a model of the
    65816, against `gsr_col_ref`, at six placements and texture columns to 256 (each texel's index checked too);
    GSR.816 and test_render on the emulated OO-2: 19 scenes in both targets compared byte for byte with the host's
    (a view in a surface's second bank, horizons off the middle, a view in two strips against it whole, a texture's
    columns either side of its bank line, OODOS's memory run out and given back), 8 of them seeded (`GSR_SEED`), the
    assembly maker held to the C one's bytes, the refusals and the memory given back.

- **G4, sound** (oogs#8), over OODOS's sound group (interface 3), every call by OOCC's calling convention
  ([docs/sound.md](docs/sound.md)):
  - **the card** (`gsn_`): `gsn_open` takes it, one program at a time, `GS_E_HELD` if another holds it;
    `gsn_close` and `gs_shutdown` give it back; the caps say what it has (`GSC_SOUND`, `snd_iface`, `snd_fw`,
    `snd_features`, `snd_mem`, `snd_free`, the caps record grown at its end); the master volumes and the mix;
  - **effects:** a sample loaded once with its format (`struct gsn_sample`), played on a free voice with its
    volume, pan, pitch and priority; stopped; `gsn_playing` by the card's own events (a one-shot's taken as done
    after events are lost);
  - **music:** MODs, `.sid` tunes and note blocks, one piece at a time: played (the last stopped first, of any
    kind), paused, resumed, stopped, their volume and state;
  - **streams:** PCM or MP3 in chunks, each sent when the card asks (its `NEED` event), never by the clock; a chunk
    over the room refused, and a failed one leaves the need standing;
  - **loads by DMA:** from memory (`SND_LOAD`) and from an open file (`SND_FLOAD`, the `_fload` and `_ffeed`
    calls), so a sound larger than the program's memory loads as a small one does; "Sound's loads and streams"
    in [docs/transfers.md](docs/transfers.md) says which to use;
  - **two modes, by the input device:** GS never takes it for sound; while the program has it open the card's
    events come through it (and to `gsi_event` as `GSI_EV_SOUND`, `struct gsn_event`), else GS polls the card's
    state; `gsn_events` says which, and moving between them at `gsi_open` and `gsi_close` loses no stream's need;
  - **the input area still changes only at `gsi_poll`:** events read between polls (by `gsn_poll`, `gsn_wait`,
    `gsn_play`) wait for it;
  - the hardware layer's sound entries in the one table; GSN.816 and test_sound on the emulated OO-2.
- **G3, DMA transfers, from memory and from files** (oogs#7), every call by OOCC's calling convention, OOCC 1.11.0 or
  later:
  - **from memory:** `gst_upload` and `gst_download` move a rectangle by DMA (OODOS 2.14's `VID_WRITE` and
    `VID_READ`, caps `GSC_RECT`) when it is large enough (packed rows: 64 bytes or more, `GST_DMA_MIN`; rows apart in
    memory: each row 384 bytes or more, `GST_DMA_ROW_MIN`, one call a row), the surface isn't locked and the memory
    is below the aperture; else through the aperture, as G1 did, which stays the path on an older OODOS and on a card
    that refuses rectangles. G1's calls are unchanged. `gst_path` forces the aperture (`GST_APERTURE`) or DMA
    (`GST_DMA`), or goes back to GS's choice (`GST_AUTO`, what `gs_init` starts with). A surface moved by DMA, or one
    a DMA transfer or a load failed on, is out of the aperture after (`GSS_MAPPED` clear);
  - **from files:** `gst_fload` loads a surface, or a run of its bytes at an offset, from a file the program has open,
    and `gst_fload_path` from a file by its path, which GS opens and closes. Both use OODOS's `VID_FLOAD`: file to card
    by DMA, never through the program's memory, so a surface larger than the program's free memory loads. They load
    bytes, not rectangles: a file's layout must match the surface's. `*loaded` is 0 after any error. Errors come back as
    GS's (`GS_E_ISDIR` added to `gs.h`);
  - **the guide:** [docs/transfers.md](docs/transfers.md), with "How data moves on the OO-2": file reads (`FS_READ`) are
    DMA from the SD card to the program's memory (with an example by `struct oodos_fs_rw`), C's `read()` doesn't link in
    OOCC 1.11.0 (oocc issue 174) and `fread()` adds a copy by the CPU (oocc issue 177), and which call to use when, with
    the times measured on the emulator (a 64 KB surface by `VID_FLOAD`, by `FS_READ` and `VID_WRITE`, and through the
    aperture);
  - the hardware table has G3's entries (`write`, `read`, `fload`); the tests' card carries GSX.816 and its files.

- **G2, drawing** (oogs#4), on G1's display and surfaces, every call by OOCC's calling convention:
  - **draw lists** (`gsl_`): fills, outlines, lines, copies, blits (AND, OR, XOR, a see-through key, 1-bit pictures
    expanded to colours) and text queued in the card's own command form and sent at once; fills, copies and blits
    clipped by GS, so pictures may hang off any edge; the first error kept for the submit; GS's own list or the
    program's, sent and gone on with when full, or kept to send again; one `VID_DRAW` a command until OODOS's
    batched draw call, for which the hardware layer keeps an empty entry;
  - **sprites** (`gsp_`): a shadow of the card's 64 sent in one call at the flip, banks of images loaded through the
    aperture, flips, depths, palette offsets, and animations moved on by frames;
  - **tiles** (`gsp_`): a tile layer with GS's map, and a world of any size in the program's memory, the rows and
    columns that come into view put into the card's map as it scrolls;
  - **fonts and text:** installed fonts opened by family and cell or by path, text of any length in them or the
    console's;
  - **safe with G1's surfaces:** a list's target, the sprites' images and a tile layer's map forgotten when their
    surface is freed, even if a new surface takes its record; everything forgotten at `gs_shutdown`; the sprite
    table sent whole again after the display is taken afresh; a list refused whole if a surface it names was locked
    or freed since it was queued; the records (`gsl_list`, `gsp_tilemap`, `gsp_font`, `gsp_anim`) versioned by
    their length, as G1's are;
  - `<gs.h>` brings `gs/gsl.h` and `gs/gsp.h`, so a program still includes it alone; G2's hardware entries (draw,
    the batched call's seam, sprites, fonts) are in G1's one hardware table.

- **G1, the core** (oogs#3): OOGS's first code, a static library (`build/oogs.lib`) built by OOCC 1.11.0 or later,
  every call by OOCC's calling convention:
  - **the core:** `gs_init` with the caps record (OODOS's versions, the video card's firmware, features, memory and
    aperture, its screen modes, the USB card, the OO-AP), versioned by its length; GS's errors beside OODOS's;
    `gs_shutdown`, which gives back everything GS took;
  - **the display:** the card's screen modes; one, two or three frame buffers on layer 0 (bitmap 640, mono, direct
    640, and 320 x 200 as bitmap 256 WIDE in a bank where the card has it); the flip, at the vertical blank, waiting
    in the call until OODOS has vertical blank events; the palette from 12-bit or 24-bit colours, read back, and
    fades between two palettes; both layers, their scroll and the border;
  - **surfaces:** made and freed, locked into the aperture, with GS unmapping the surfaces not locked to make room;
  - **transfers:** rectangles between the program's memory and a surface through the aperture, by a copy in assembly
    that crosses banks;
  - **input and timing:** the keys held and the mouse in a state area read by plain loads, brought up to date at each
    poll, and the events kept for `gsi_event`; waiting asleep for input; the millisecond clock, the frame counter and
    frame pacing.
  - **after review:** `struct gsd_layer` starts with `len`, as GS's other records; `gs_init` needs OODOS 2.12's
    video interface 4 with a video card (`GS_E_UNSUPP` before it); layer 0 is emptied before the frame buffers are
    freed; `gs_shutdown` frees the surfaces left after `gsd_close`; a keyboard or mouse unplugged clears what it
    held; `gsi_pace` before `gs_init` is `GS_E_INIT`, and `gs_init` puts the interval and the pace back.
