# OOGS design outline

Status: proposed, 2026-12-21. Nothing here is built until the owner settles the open questions.

## Purpose and scope

OOGS (One Off Graphics & Sound, "GS") is the OO-2's shared library for games and multimedia programs: one way to
set up the screen, draw, play sound, read input and pace a frame, so programs stop reinventing them. It is OOLIB's
successor. On the OO-1, OODOS 1 shipped OOLIB inside the OS; OODOS 2 adds no graphics library, so GS lives in its
own repo, `oogs`.

- **Covers:** graphics, sound, input and timing. The name says graphics and sound, but games need input and a frame
  clock in the same place, as OOLIB had them.
- **Clients:** games first (Wolfenstein 3D, then DOOM), demos, music and media players, and OOGUI, which builds on
  GS's display, surfaces and drawing.
- **Hardware:** the OO-2 video card (ID `$93`), the sound card, the USB card's input and the OO-AP when present.
- **Goals carried from OOLIB:** one way to do each thing; anything done many times a frame costs a call into the
  library, never an OS call; the system owns what is shared; a program leaves nothing behind.

## Layering and principles

GS sits between programs and OODOS 2, and nothing below it knows it exists.

```mermaid
flowchart TD
    games["Games, demos, players<br/>link GS alone"]
    apps["Desktop apps<br/>link OOGUI, which links GS"]
    oogui["OOGUI (repo oogui)<br/>windows, controls, widgets, themes"]
    gs["OOGS, static library (repo oogs)<br/>graphics, sound, input and timing<br/>caps choose a hardware or a software path"]
    os["OODOS 2<br/>ownership, cleanup, the VID_ and sound calls, files, memory<br/>ships OOUI, the text UI library"]
    video["Video card<br/>ID $93"]
    sound["Sound card"]
    usb["USB card<br/>keyboard, mouse, pads"]
    ooap["OO-AP<br/>when present"]
    games --> gs
    apps --> oogui --> gs
    gs --> os
    os --> video
    os --> sound
    os --> usb
    os --> ooap
```

- **Dependencies only point down.** OOGUI uses GS, GS uses OODOS 2. GS never depends on OOGUI, so a game links GS
  alone.
- **OODOS keeps mechanism, GS keeps policy.** Ownership, arbitration and cleanup stay in the OS, because a library
  can't recover from a program that crashes. How to draw, mix or pace a frame lives in GS.
- **Caps drive every path.** GS asks the hardware what it has at startup and falls back to software for the rest.
- **The right path for each job.** Small or scattered access goes through the aperture, bulk data by DMA, and
  drawing by card commands.
- **OOGUI follows OOUI's model where it can:** the same event records and control concepts, so an app can move from
  a text UI to a graphical one without a rewrite.

## Linking and ABI

GS ships as a static library linked into each program, built so a loadable form is cheap to add later (decided
2026-12-21).

- **Static now:** a game always runs on the GS it was tested with, which DOOM's bit-exact demos depend on. No OODOS
  work is needed: the `.816` format has relocations but no imports. Unused code is stripped, and a program ships as
  one file.
- **One versioned entry point:** `gs_init(version, &caps)` is the first call. It returns GS's own version, and the
  caps.
- **No reaching into internals:** programs use GS's calls and its published records only, never its private data or
  routines.
- **A hardware layer kept separate:** the code that turns caps into card commands sits behind one internal table.
  It is the one part that could later become loadable, so old games gain new hardware without a rebuild, as DirectX
  drivers did.
- **Calling convention:** OOCC's, so C and ca65 assembly both call GS. The hot paths are hand-written in assembly.
- **Costs to respect:** a call into GS is a `JSL`/`RTL`. An OODOS call costs far more, so GS calls OODOS at setup and
  a few times a frame, never per pixel or per sprite.

## Caps and hardware paths

GS reads the hardware once at `gs_init` and picks a hardware or software path for each feature, so one binary runs
on any card firmware, with or without an OO-AP.

| Cap | Read from | Software path when absent |
| --- | --- | --- |
| Card memory | DP_MEMSIZE (64 KB units) | none: GS sizes its pools to it |
| Screen modes | MODES / MODEINFO | 640×480 only |
| Draw commands | DP_FEATURES byte 2 bit 0 | CPU drawing through the aperture |
| Text cursor, mouse pointer | byte 2 bits 4, 5 | a sprite |
| Scaled column (Wolf) | new feature bit, proposed | CPU column loop |
| Textured column and span (DOOM) | new feature bit, proposed | CPU loop, with the stride and colormap ports if present |
| Stride and colormap ports | new feature bit, proposed | plain aperture stores |
| 24-bit palette | new feature bit, proposed | 12-bit, rounded |
| Windowed aperture | new feature bit, proposed | the flat 512 KB aperture |
| OO-AP | its card's ID and DP_FEATURES | fixed-point math on the 65816 |
| Sound card features | its DP_FEATURES | the feature is off |

The caps record is published and versioned by its length, as OODOS's records are, so a newer GS can add fields
without breaking older programs.

## Modules

GS is ten modules, each a prefix in the API. Bulk data goes by DMA, drawing by card commands, and small or scattered
access through the aperture.

| Module | Prefix | What it does | Built on |
| --- | --- | --- | --- |
| Core | `gs_` | init, caps, version, errors, shutdown | `VID_INFO`, the cards' DP_FEATURES |
| Display | `gsd_` | mode set, front and back surfaces, `flip()` on vertical blank, palettes and fades, the two layers | `VID_OPEN`, `VID_SCREEN`, `VID_LAYER`, `VID_PALSET` |
| Surfaces | `gss_` | alloc and free; `lock()` and `unlock()` map through the aperture, GS tracking aperture room and unmapping as needed | `VID_ALLOC`, `VID_MAP`, `VID_UNMAP` |
| Transfers | `gst_` | one `upload(rect)` and `download(rect)` that pick the path by size: aperture stores under about 100 bytes, DMA above | the aperture, RECT_WRITE and RECT_READ |
| Draw lists | `gsl_` | queue fills, copies, blits, lines and text; submit the list at once; wait or don't | `VID_DRAW`, a batched draw call |
| Sprites, tiles, text | `gsp_` | a shadow sprite table sent at vertical blank, sprite banks and animation, tile maps and scrolling, fonts and text | `VID_SPRITES`, layers, `FNT_OPEN` |
| Game rendering | `gsr_` | scaled columns (Wolf), textured columns and spans with colormaps (DOOM), on the card when it has them, else in software, with OO-AP jobs for the math | card commands, the OO-AP |
| Images and assets | `gsa_` | load images, palettes, fonts, tiles and sounds from files into handles; an asset bank format | `VID_FLOAD`, the sound card's loads |
| Sound | `gsn_` | effects with priorities and voices, music (tunes, `.sid`, modules), streams, volume and mix | the sound card's calls |
| Input and timing | `gsi_` | keyboard state and events, the mouse, pads and joysticks; the frame counter, a millisecond clock, frame pacing | OODOS's event and input calls, vertical blank |

The frame loop a game writes:

```c
gs_init(GS_VERSION, &caps);
gsd_mode(640, 480);  gsd_buffers(2);           /* front and back */
while (!quit) {
    gsi_poll(&in);                              /* keys, mouse, pads */
    update_game(&in);
    gsl_begin(back);  draw_world();  gsp_sprites();  gsl_submit();
    gsd_flip();                                 /* at vertical blank */
}
gs_shutdown();
```

## What OODOS 2 must add

OODOS keeps the mechanism (ownership, arbitration, cleanup however a program ends) and GS the policy. Three
additions are mechanism, so they belong in OODOS. All three are already on its deferred list (programmer's guide,
chapter 8, "Not in 2.0").

1. **RECT_WRITE and RECT_READ from program memory, by DMA.** Today a program reaches a surface only through the
   aperture or from a file (`VID_FLOAD`). This is what lets DOOM render into a RAM bank and send the frame in about
   4 ms.
2. **A batched or non-waiting draw call.** `VID_DRAW` sends one command and waits for it, about 14 µs each. GS's draw
   lists need many commands for one call, and a way to go on without waiting.
3. **Vertical blank (and the line and collision interrupts) as events.** GS paces frames and sends the sprite table
   at vertical blank.

Also to confirm with OODOS: how input reaches a program (OOLIB's event area, or calls), and whether sound needs a
shared mixer service when two programs want sound.

## What the video card must add

The card's additions follow the video feature list's tiers (oo-2 `hw/design.md`, Video). GS works without any of
them, more slowly.

| Addition | Tier | What GS gains |
| --- | --- | --- |
| 32 MB card memory | 1 | room for textures, colormaps and several frames |
| General bitmap layer: format from the surface, SCALE, ORIGIN and crop | 1 | DOOM's 320×200 shown doubled and centred in any mode |
| Scaled-column command | 1 | Wolfenstein 3D's walls and sprites drawn by the card |
| Textured column and span commands with colormap | 1 | DOOM's per-pixel work off the 65816 |
| Auto-stride pixel port and colormap port | 1 | a faster software path: about 15–20 cycles a column pixel instead of 30–40 (estimate) |
| 24-bit palette | 2 | DOOM's PLAYPAL and smooth fades |
| 1024×768 mode | 2 | a larger desktop for OOGUI |
| RGB565 and ARGB8888 surfaces | 2 | deeper colour for images and OOGUI |
| Windowed aperture | 3 | pointers into any part of a large surface |

Each addition sets a feature bit, which GS reads into its caps.

## The plan

GS is built in steps, as OOLIB's L1–L6 were. Each step is a branch, reviewed and merged on its own, tested on the
emulator. Each ships its software path first, and its hardware path when its gate opens.

1. **G1, the core:** `gs_init`, caps, display, surfaces, transfers through the aperture, input and the frame clock.
   Runs on today's OODOS 2 and card.
2. **G2, drawing:** draw lists, sprites, tiles, fonts and text. The lists send one command at a time until OODOS has
   a batched draw call.
3. **G3, DMA transfers.** Gate: OODOS's RECT_WRITE and RECT_READ from program memory.
4. **G4, sound:** effects, music and streams on the sound card.
5. **G5, Wolfenstein 3D rendering:** scaled columns in software, OO-AP ray casting when present. Gate for the
   hardware path: the card's scaled-column command.
6. **G6, DOOM rendering:** textured columns and spans in software, then on the card. Gates: the card's column and
   span commands, and the stride and colormap ports for the faster software path.
7. **G7, assets:** the asset bank format and its loaders, settled once G1–G6 show what games load.

OOGUI can start once G1 and G2 are merged, since it needs only the display, surfaces and drawing.

## Open questions

- [ ] Does OODOS give input as OOLIB's event area (plain loads, no call) or as calls?
- [ ] Does sound need an OODOS mixer service, or is the sound card claimed by one program at a time, as on the OO-1?
- [ ] Asset bank format: one file of images, palettes and sounds, or loose files?
- [ ] Which calling convention for the hot paths: OOCC's, or a register convention for assembly callers?
- [ ] Which OOCC version is GS's minimum?
- [ ] Does Wolfenstein 3D stay ahead of DOOM?
- [ ] Who writes `oogs`: one agent, or one per module?

## References

- oo-2 `hw/design.md`, Video: the card, its commands, the aperture, DMA.
- oodos `docs/oodos2-programmers-guide/08-video.md`: the `VID_` calls and what OODOS 2 defers.
- oodos history, `hw/oolib.md` (OODOS 1's OOLIB design record): the model GS follows.
- ooap `docs/design.md`, "Game workloads": the Wolfenstein 3D and DOOM split between CPU, OO-AP and video card.
