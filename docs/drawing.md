# OOGS drawing: draw lists, sprites, tiles, fonts and text

This part of the reference covers G2: draw lists (`gsl_`, `<gs/gsl.h>`) and sprites, tiles and fonts (`gsp_`,
`<gs/gsp.h>`), both brought by `<gs.h>`. It builds on G1's display and surfaces ([reference.md](reference.md)). The headers say the same of each
call, beside its declaration; where the two differ, that is a fault to fix. The rules every call keeps are G1's: OOCC's
calling convention, 0 or an error, records versioned by their length, published records read and never written.

- [Draw lists: gsl_](#draw-lists-gsl_)
- [Sprites: gsp_](#sprites-gsp_)
- [Tiles: gsp_](#tiles-gsp_)
- [Fonts and text](#fonts-and-text)
- [Pictures](#pictures)
- [What today's OODOS sets the limits of](#what-todays-oodos-sets-the-limits-of)

## Draw lists: gsl_

A draw list holds the card's draw commands for one submit. The program queues a frame's drawing, then sends it all
at once; the card draws it, and GS touches no pixel.

```c
gsl_begin(gsd_back());                          /* GS's own list, drawing into the back buffer */
gsl_clear(0);
gsl_keyed(pics, &title, 0, 0, 255);             /* a picture, entry 255 see-through */
gsl_fill(0, 184, 320, 16, 8);                   /* a status bar */
gsl_text(8, 184, 0, 15, 8, GSL_TRANSP, "FLOOR 1");
gsl_submit(GSL_WAIT);
gsd_flip();
```

| Call | What it queues |
|---|---|
| `gsl_fill(x, y, w, h, v)` | a rectangle of value `v` |
| `gsl_clear(v)` | the whole target |
| `gsl_rect(x, y, w, h, v)` | a rectangle's outline, a pixel wide |
| `gsl_line(x0, y0, x1, y1, v)` | a line, both ends drawn |
| `gsl_copy(src, &r, x, y)` | rectangle `r` of `src` at (x, y); both of one format; `src` may be the target |
| `gsl_blit(src, &r, x, y, flags, key, fg, bg)` | the card's BLIT: AND, OR or XOR with the destination; a key value left out; an I1 source expanded to `fg` and `bg` |
| `gsl_keyed(src, &r, x, y, key)` | a picture with a see-through value |
| `gsl_text(x, y, font, fg, bg, flags, s)` | text, [below](#fonts-and-text) |
| `gsl_vsync()` | a wait for the next vertical blank: what follows is drawn after it |

- **The target.** `gsl_begin(s)` empties the selected list and sets where it draws: a surface, or 0 for the back
  buffer. `gsl_target(s)` changes it for what is queued after.
- **Clipping.** Coordinates are signed. A fill, a copy or a blit is clipped to its surfaces by GS, so a picture at
  x -8 draws its part right of the edge; the card clips lines and text itself. What is clipped away entirely queues
  nothing.
- **Values** are the target's format's: the low bits for I1, I4 and I8, the `$0RGB` word for RGB444.
- **Errors.** Each queue call returns 0 or its error, and the list keeps its first one: `gsl_submit` returns it, so a
  program may check only the submit. A command the card refuses stops the sending there, the commands before it
  drawn; `gsl_submit` returns the card's error.
- **Locked surfaces.** The card takes back from the aperture any surface a command names (G1's
  [surfaces](reference.md#surfaces-gss_)), so none may be locked when the list goes. A queue call that names a
  locked surface is refused (`GS_E_STATE`), and so is the send: before sending anything, GS checks every surface
  the list names, and sends nothing if one is locked (or freed). A program that locked one after queuing unlocks it
  before the submit.
- **Surfaces freed.** A list's target is GS's record of the surface: when it is freed (or at `gs_shutdown`) the
  list has no target, and the queue calls refuse until `gsl_begin` or `gsl_target` names another, even if a new
  surface has taken its record. The commands name surfaces by the card's handles, so a `GSL_KEEP` list naming a
  surface freed since is refused when sent, and is built again after any surface it names is freed: a later
  surface may be given the same handle.
- **The lists.** GS's own list has 1,024 bytes, some 70 fills. A program may give its own, of `GSL_MIN` (26) bytes
  or more: `l.len = sizeof l; gsl_init(&l, buf, size, flags)`, then `gsl_select(&l)` (0 selects GS's own again).
  Text in a list smaller than 254 bytes goes in as many commands as its room needs. A list that fills is sent and emptied by the queue call
  that found it full, and goes on. A list made with `GSL_KEEP` keeps its commands after a submit, to be sent again (a
  screen built once and drawn each frame); one that fills refuses the next command with `GS_E_FULL`. A list's buffer
  lies in one bank, as OODOS takes a command's arguments.

### Waiting or not

`gsl_submit(GSL_WAIT)` returns when the card has drawn the list; `GSL_NOWAIT` returns once it is sent, and
`gsl_wait()` waits for every list sent. On today's OODOS each command goes by `VID_DRAW`, which comes back once the
card has drawn it, so both return with the list drawn and `gsl_wait` returns at once. With OODOS's batched call the
card may still be reading a list's buffer after a `GSL_NOWAIT` submit; GS waits for it itself before the list
changes (`gsl_begin`, a queue call, `gsl_init` or `gsl_select` on it), so the program needn't.

**The seam for OODOS's batched call.** OODOS's batched or non-waiting draw call (O2, oodos issue 200) sends many
commands in one call; the OODOS GS's tests run on (the Makefile's `OODOS_PIN`, after 2.17) doesn't have it. GS's
hardware layer has an entry for it, empty today: when OODOS has the
call, `gs_init` sees it in OODOS's video interface version and fills the entry, and `gsl_submit` sends each list in one
call, with `GSL_NOWAIT` returning before the card has drawn it. The list's form is already the card's (each command its
operation, its arguments' length, then its arguments), so nothing is rebuilt. A program written now gains it by
relinking.

## Sprites: gsp_

The card's 64 sprites, each 8, 16, 32 or 64 pixels a side, at 4 or 8 bits a pixel, drawn from one surface of images.
GS keeps a **shadow** of the sprite table: `gsp_set`, `gsp_move`, `gsp_image`, `gsp_attr`, `gsp_hide` and the
animations change the shadow, at no OODOS call, and `gsp_send` gives the card the entries changed since the last send,
in one call (`VID_SPRITES`).

**Sent at the flip.** On today's OODOS the table is sent after the flip: `gsp_flip()` is `gsd_flip()` then
`gsp_send()`, so the entries go just after the flip's wait for the vertical blank returns, early in the blank that
shows the new frame. That is as near as GS can come today, not a promise: a busy machine may delay the call past the
blank's end, and a sprite then moves a little way down the frame. With `gsd_interval(0)` the flip doesn't wait for
the blank, and the sprites lead their frame by up to a frame. When OODOS has vertical blank events (O3, oodos issue
199), GS sends them in the blank itself.

**The display taken again.** After `gsd_close` and `gsd_mode`, OODOS gives a sprite table with every entry off and no
image surface: GS marks every entry to be sent at the next `gsp_send`, and forgets the image surface, so
`gsp_images` names it again (`gsp_load` is `GS_E_STATE` until then). An image surface freed is forgotten the same way;
`gs_shutdown` forgets the banks, the shadow and the animations too.

**Banks and images.** `gsp_images(s, flags)` names the image surface and turns the sprites on. A **bank** is a run of
same-sized images in it: `gsp_bank(bank, offset, w, h, bpp, count, &step)`, the first image at `offset` 256-byte units
into the surface (the card finds an image by such a unit), each next `step` units on: the image's bytes rounded up to
256. The easy image surface is 256 pixels wide at GS_I8, each of its rows one unit, so image n of a bank is at row
`offset + n * step`. `gsp_load(bank, first, count, pixels)` puts images there from the program's memory, through the
aperture.

```c
gss_alloc(256, 64, GS_I8, 0, &sprimg);
gsp_images(sprimg, 0);
gsp_bank(0, 0, 16, 16, 8, 8, 0);                /* 8 images, 16 x 16 at 8 bits: rows 0-7 */
gsp_load(0, 0, 8, guard_pixels);
gsp_set(0, 0, 0, 100, 80, GSP_FRONT);
```

**Attributes.** `gsp_set`'s `attr`: a depth (`GSP_BEHIND` both layers, `GSP_BETWEEN` them, `GSP_FRONT`; none hides it),
`GSP_HFLIP` and `GSP_VFLIP`, `GSP_GROUPS(g)` (collision groups), `GSP_PALOFS(p)` (a 4-bit image's palette offset) and
`GSP_FULL`. Sprite 0 is in front of sprite 1, and so on.

**Positions** are the card's: 10 bits each way, wrapping at 1,024, so a sprite at x -8 shows its part right of the
screen's left edge. Without `GSP_FULL` they are in 320 x 240's units, each pixel 2 x 2 on the screen; with it (and
`gsp_images`'s `GSP_FULL`) in the screen's own pixels.

**Animation.** A `struct gsp_anim` lists a bank's images, each shown for `ticks` frames, looping with `GSP_LOOP`.
Its `len` is set to `sizeof` the record. `gsp_play(n, &a)` starts it on sprite n; `gsp_animate(frames)` moves every animation on (once a frame, usually);
`gsp_playing(n)` says whether it still plays. `gsp_set` and `gsp_image` stop it.

```c
static const uint16_t walk[4] = { 0, 1, 2, 1 };
static const struct gsp_anim walking = { sizeof walking, walk, 4, 6, GSP_LOOP };

gsp_play(0, &walking);
for (;;) {
    gsp_animate(1);
    gsp_move(0, x, y);
    /* ... draw the frame ... */
    gsp_flip();
}
```

`gsp_resend()` marks every entry to be sent again, for a program that took the display again (OODOS gives it a sprite
table with every entry off). `gsp_entry(n)` gives an entry's 8 bytes as the card takes them.

## Tiles: gsp_

A **tile layer** shows a map of tiles, 8 x 8 or 16 x 16 at 4 or 8 bits a pixel, doubled (320 x 240 in 640 x 480).
`gsp_tiles(&t, layer, tiles, flags)` makes the map (a surface of GS's, every entry tile 0) and shows the layer:
`tiles` is the program's surface of tiles (tile n at n times a tile's bytes, its rows in order), and `flags` the
layer's: `GSP_T16`, `GSP_T8BPP`, `GSP_MAPW64` and `GSP_MAPH64` (else 32 entries each way); the record's `len` is set
to `sizeof` it first. Layer 1 is the usual one: layer 0 is the frame buffers' while there are any (`GS_E_STATE`).
`gsp_tiles_free` hides the layer and frees the map. A record that holds a map is refused by `gsp_tiles`
(`GS_E_STATE`): free it first. A second tile layer made on the same layer replaces the first, whose map is freed and
whose record the tile calls then refuse (`GS_E_BADARG`), as they do after `gs_shutdown`.

A map entry is `GSP_TILE(n)` (0-1,023) with `GSP_THFLIP`, `GSP_TVFLIP` and `GSP_TPALOFS(p)` (a 4-bit tile's palette
offset). `gsp_tile_put` and `gsp_tile_rect` put entries in the card's map, and `gsp_tile_scroll` scrolls the layer,
wrapping at the map's size.

**A world.** `gsp_world(&t, world, w, h)` shows a map as large as the program likes, in its own memory (it may be over
64 KB), and `gsp_view(&t, x, y)` scrolls it so the view's top left is the world's pixel (x, y). GS keeps a window of
the world in the card's map, as many tiles as the map has, and moves it as little as the view needs: the columns and
rows that come into view are put in the map where they wrap to, and the layer is scrolled. A step of a pixel or a tile
costs a column or a row of entries through the aperture; a jump further than the map reloads it, up to 4,096 entries
each placed with a 32-bit multiply, which is slow for now: a game jumps (a new level, a teleport) between frames. Beyond the world's
edges the entries are tile 0. The map must be a tile wider and taller than the view: with 8 x 8 tiles a 64 x 64 map;
with 16 x 16, 32 x 32 does in 640 x 480.

```c
t.len = sizeof t;
gsp_tiles(&t, 1, tileset, GSP_T8BPP | GSP_MAPW64 | GSP_MAPH64);
gsp_world(&t, level, 256, 128);
for (;;) {
    gsp_view(&t, camera_x, camera_y);
    gsp_flip();
}
```

## Fonts and text

Text is drawn by a list, `gsl_text(x, y, font, fg, bg, flags, s)`, into any surface: the characters of `s` (code page
437) from (x, y), each 8 pixels on from the last, `fg` on `bg`, or on nothing with `GSL_TRANSP`. There is no wrap;
what falls off the target isn't drawn. A string of any length is sent as the card takes it, 237 characters a command.
`gsl_textn` takes a count, for characters that may hold a 0. `gsp_text_width(font, s)` gives the pixels across.

A font is 0, the console's (8 x 16), or one opened from those installed on the system volume (OODOS 2.9's font
manager, its chapter 10): `gsp_font_open("Gohufont", 8, 14, &f)` by family and cell, or by a path to a PSF2 file.
The record's `len` is set to `sizeof` it first (`gsp_font_console` sets it). Cells up to 8 x 16 (`GS_E_UNSUPP` over
that, as OODOS says it); the card draws each character 8 across whatever the font's width, so a narrower font's characters
are 8 apart. `gsp_font_close(&f)` closes it; OODOS closes what a program leaves open, however it ends.

## Pictures

An 8-bit picture in the program's memory goes into a surface of its own once, by G1's `gst_upload`, and from there to
the frame by a list each time it is drawn: `gsl_copy` as it is, `gsl_keyed` with a see-through value. Many pictures may
share a surface (a sheet), each a rectangle of it. A 1-bit picture (a shape, a cursor) is drawn in any colours by
`gsl_blit` with `GSL_EXPAND`.

## What today's OODOS sets the limits of

- **One command a call.** Each command of a list is a `VID_DRAW`, some 14 µs each on top of the card's own time;
  `GSL_NOWAIT` waits all the same. OODOS's batched call (O2) lifts both, [above](#waiting-or-not).
- **The sprites at the flip.** The table goes after `gsd_flip` returns, early in the blank; vertical blank events (O3)
  send it in the blank itself.
- **Draw commands needed.** A list is drawn by the card's commands (caps `GSC_DRAW`);
  on a card without them `gsl_submit` returns `GS_E_UNSUPP`. Drawing by the CPU through the aperture in their place is
  not built.
