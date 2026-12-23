# Changelog

## Unreleased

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
