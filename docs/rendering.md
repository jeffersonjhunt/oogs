# OOGS game rendering: scaled columns

This part of the reference covers G5a: scaled columns drawn in software (`gsr_`, `<gs/gsr.h>`, brought by `<gs.h>`).
The header says the same of each call, beside its declaration; where the two differ, that is a fault to fix. The rules
every call keeps are G1's ([reference.md](reference.md)).

- [What it is for](#what-it-is-for)
- [The calls](#the-calls)
- [The pixel rule](#the-pixel-rule)
- [Where the posts go: a surface or a frame in memory](#where-the-posts-go-a-surface-or-a-frame-in-memory)
- [The scalers, and the memory they take](#the-scalers-and-the-memory-they-take)
- [The times measured](#the-times-measured)
- [What it doesn't do, and why](#what-it-doesnt-do-and-why)

## What it is for

A **scaled column** is one column of a texture, stretched or shrunk to a height on the screen and centred on one row:
the view's middle, or a horizon the set names. Many games draw with nothing else:

- **A ray-cast game** (Wolfenstein 3D and its kind) casts a ray for each screen column, finds the wall it meets and
  how far away it is, and draws that wall's texture column at a height that shrinks with the distance. A frame of
  walls is one post for each screen column, or fewer, wider ones where neighbouring columns match.
- **A 2.5D or sprite-scaling game** draws a scaled picture (a pillar, a tree, a building's face) standing on the
  horizon, centred on it as the walls are, as side-by-side posts of the picture's columns, all at the picture's
  height. A picture placed at its own row (a pseudo-3D road's objects, each on the road at its distance) needs each
  post's own placement: that is G5b's.

GS draws a whole frame's list of posts in one call, `gsr_cols`. A post is `w` screen columns from `x`, each showing the
same texture column at height `h`; the list is walked in assembly and each column drawn by straight code made for its
height (a *scaler*), so a program pays for no call a column. A post may hang off either edge of the view.

Use it when a frame is mostly vertical texture runs centred on one row. It isn't the tool for floors and ceilings
(spans), for a view whose horizon moves from frame to frame (columns centred anywhere: G6's textured columns), or for
pictures with see-through texels (G5b's sprite runs).

## The calls

```c
struct gsr_view v = { sizeof v };
gsr_set *set;
gsr_tex *walls;
static struct gsr_col cols[320];

v.surf = gsd_back();                   /* or v.mem = a frame in memory, v.pitch its row's bytes */
v.x0 = 0;  v.y0 = 0;  v.width = 320;  v.height = 160;
v.hmax = 512;                          /* the tallest post drawn as itself */
v.texh = 64;                           /* 64 texels in a texture column */
gsr_open(&v, &set);                    /* when the view changes: nothing is built yet */
gsr_tex_open(texels, 65536ul, &walls); /* texture columns, 64 bytes each */

/* each frame: the game's ray cast fills cols[0..n-1] */
cols[i].x = x;  cols[i].w = 1;  cols[i].h = height;  cols[i].tex = column * 64ul;
gsr_cols(set, walls, cols, n);
gsd_flip();
```

| Call | What |
| --- | --- |
| `gsr_open(v, &set)` | a set of scalers for view `v`: its target, its size (the clip), `hmax` (even, 2-512), `texh` (1-256) and its placement (`rule`, `row0`: 0 and 0 centre the posts on the view's middle). 8 sets at most |
| `gsr_close(set)` | the set closed, every scaler made for it freed; `gs_shutdown` closes every set |
| `gsr_info(set, &i)` | what the set holds: the heights made, their bytes of code, the memory it has from OODOS and in how many blocks; and the posts the last `gsr_cols` drew |
| `gsr_tex_open(ram, bytes, &t)` | a texture: texels in the program's memory, across as many banks as they take, a column named by its offset. 32 at most |
| `gsr_tex_close(t)` | the texture forgotten (GS keeps no copy: the program's memory is the texture) |
| `gsr_cols(set, t, c, n)` | posts `c[0]` to `c[n - 1]` drawn, in order, a later one over an earlier |
| `gsr_path(path)` | `GSR_AUTO` (from `gs_init`), `GSR_SOFT`, or `GSR_CARD` (`GS_E_UNSUPP` until a card has the command) |
| `gsr_col_ref(dest, pitch, tex, texh, h, vh, rule, row0)` | one column by the pixel rule, in plain C: the rule's statement and the tests' oracle |

`struct gsr_col` is 10 bytes: `int16_t x`, `uint16_t w`, `uint16_t h`, `uint32_t tex`. A texture column is `texh`
bytes in a row, its top texel first, so a 64 × 64 wall texture stored column by column is 64 columns at offsets 0, 64,
128 and on, and a 64 KB bank holds 1,024 of them. A texture may be larger than a bank (a game's walls together, in
one record), but each column must lie in one bank: from a bank's start, columns whose height divides 65,536 (64, 128,
32) always do; others are placed so none crosses a bank's line, and one that does is refused. GS reads the texels as
it draws: a program may change them between calls (an animated wall).

`gsr_info`'s `posts` is the posts the last `gsr_cols` on the set walked: `n` after a success, and after an error the
posts before the one refused (those drawn), so a game knows where its list stopped.

**Errors.** `gsr_open`: `GS_E_BADARG` (the record short, both targets or none, a surface that isn't GS's, isn't
`GS_I8` or isn't `GSS_BANK`, the view outside its target or not within one bank, `hmax` odd or out of range, `texh`
or the placement out of range), `GS_E_FULL`, `GS_E_NOMEM`. `gsr_tex_open`: `GS_E_BADARG` (no texels, or past the
24-bit addresses). `gsr_cols`: `GS_E_BADARG` (a set or texture not open, no posts with `n` over 0, a post's texture
column past the texture or across a bank: the posts before it are drawn and none after), `GS_E_STATE` (the
set's surface freed since `gsr_open`, or no display held), `GS_E_NOMEM` or `GS_E_FULL` (a scaler couldn't be made:
the posts before it are drawn), `GS_E_UNSUPP` (`GSR_CARD`). `n` 0 draws nothing and returns 0.

## The pixel rule

For a post of height `h` on a view `vh` rows tall, from a texture column of `texh` texels, centred in a rule `rule`
rows tall (the view's own height when the set gives 0) whose row `row0` is the view's row 0:

- its top is the view's row `(rule - h) / 2 - row0`, the division taken toward zero: `(vh - h) / 2` with the set's
  `rule` and `row0` both 0;
- row `r` of the post (`r` from 0 at its top) shows texel `(texh × r + texh - 1) / h`;
- only the view's rows 0 to `vh - 1` are written: a post taller than the view shows its middle.

Put another way, texel `t` fills the post's rows `t × h / texh` to `(t + 1) × h / texh - 1`, each division rounded
down. With `texh` 64 it is the classic ray-cast game's rule for walls of 64 texels.

`gsr_cols` draws an odd `h` as the even height below it, 0 as 2, and anything over the set's `hmax` as `hmax`:
there is a scaler for each even height. `gsr_col_ref` draws any height exactly, as the rule says, and doesn't take
it to an even one; a test of `gsr_cols` takes the height to an even one first, as `gsr_cols` does. A post's columns
left of the view (negative `x`) and at or past its width aren't drawn.

**Other texture heights.** `texh` is the set's, from 1 to 256: 64 for 64 × 64 textures, 32 or 128 for others, any
height between. The rule is the same with `texh` in it; the scalers are made for it.

**The placement.** A set's `rule` (0-8,192, 0 the view's height) and `row0` (0-8,191) say where its posts are
centred, and cost nothing a column: they are built into the scalers.

- **A horizon off the view's middle.** A game with its horizon lower or higher than the view's middle (a fixed tilt,
  a view whose top rows the status shares) gives `rule` twice the horizon's row and `row0` 0; a horizon above the
  view's top is `row0` past it. A post that lies wholly outside the view draws nothing.
- **A view in strips.** A game that draws one view as two or more strips (a target that holds only part of it at a
  time, a 640-wide frame by its banks, a view cut at a status bar) opens a set for each strip, each with the whole
  view's height as `rule` and the strip's first row in it as `row0`, and draws the same posts with each: together the
  strips are the whole view, pixel for pixel.

A horizon that moves from frame to frame (looking up and down, a view that bobs) needs a set for each place it can
be, as the scalers are made for the placement: that is G6's textured columns.

## Where the posts go: a surface or a frame in memory

A view has one target, and its bytes must all lie in one 64 KB bank: the scalers store through the bank register, a
row at a time, with no address arithmetic of their own.

- **A surface** (`v.surf`): `GS_I8`, held at a bank's start (`GSS_BANK`, caps `GSC_BANK`, the card's firmware 1.1),
  the view within one of its banks: its first 64 KB, or any 64 KB after (a surface larger than a bank is drawn by
  strips, a set for each bank's rows: see the placement). A 320 × 200 back buffer from `gsd_buffers` is such a
  surface, its 240 rows from the layer's height 76,800 bytes: rows 0 to 203 in its first bank, 205 to 239 in its
  second, and row 204 across the line between them. GS locks it for each
  `gsr_cols` and unlocks it after; a lock the program holds stays, so a program that locks the back buffer for its
  whole frame saves OODOS's `VID_MAP` at each call. A program that also sends draw commands at the surface (`gsl_`)
  unlocks it first, as `gss.h` says, and doesn't mix the two within one frame's view.
- **A frame in memory** (`v.mem`, `v.pitch`): any layout, one byte a pixel, rows `pitch` apart. A 320 × 200 frame at a
  bank's start (OODOS's `MEM_ALLOC` with `MAF_BANK`) is the plain case; the frame goes to a surface after by
  `gst_upload`, by DMA. A game that builds its whole frame in memory (walls, then its own floors or sprites) draws
  there.

The two cost the same to draw: the store through the aperture is no slower than one into memory (the times below).
A frame in memory then costs its upload, about 4 ms for 64,000 bytes by DMA.

## The scalers, and the memory they take

A scaler is straight 65816 code for one even height: no loop, no branch. For each texel that shows, `LDY #t` (or `INY`
for the next one) and `LDA [r0],Y`; for each row of the view the post covers, `STA row,X`; then `RTL`. It costs about
5 cycles a row and 8 or 9 a texel. The walk sets the bank register to the view's bank, X to the column's offset and r0
to the texture column, and calls the scaler for each column of a post.

**Made the first time.** `gsr_open` builds no scaler. The first post drawn at an even height that has none makes it,
for posts that draw at least one column; the frame's later posts at that height reuse it. Making one took 2.9 ms of
machine time on average (every height to 512 at a 200-row view, the drawing of one column with each), so a frame
that meets 100 heights for the first time costs some 0.3 s more, once. A game that wants none of that during play
draws one post at every height it will use while it loads (a list of `hmax / 2` posts, one call).

**Where they live.** In the program's memory from OODOS (`MEM_ALLOC`, never across a bank): the set's table, 4 bytes
for each even height (1 KB at `hmax` 512), and blocks of code, the first 4 KB and each after twice the last, to 32 KB.
Each scaler is placed whole in one block, so each lies within one bank. `gsr_close` frees all of it (`MEM_FREE`), and
`gs_shutdown` closes every set; `gsr_info` says what a set holds now.

**How much, at the largest view.** A 320 × 200 view is the largest one bank holds (64,000 bytes). Every even height to
512 made for it:

| View height | texh | Scalers made | Code | Memory held (table, blocks) |
| --- | --- | --- | --- | --- |
| 200 | 64 | 256 | 160,226 bytes | 193,536 bytes in 9 blocks |
| 200 | 128 | 256 | 191,221 bytes | 226,304 bytes in 10 blocks |
| 200 | 32 | 256 | 143,197 bytes | 160,768 bytes in 8 blocks |
| 120 | 64 | 256 | 108,881 bytes | 128,000 bytes in 7 blocks |

A scaler's code grows with the rows it stores (up to the view's height) and the texels it shows (up to `texh`), so a
post taller than the view costs no more than one as tall as it. A game that draws only some heights holds only theirs.
A program's memory plan counts the full figure for its view, as a set may come to hold every height.

## The times measured

On the emulated OO-2 at 10.23 MHz, OODOS 2.14 (oodos at oogs's `OODOS_PIN`), by GSR.816's `bench`
(`OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-build/test_gs_render`, [test/README.md](../test/README.md)): each figure is
ten calls of `gsr_cols` timed by the machine's millisecond clock, the scalers made first, into the 320 × 200 back
buffer (locked for the frame) unless it says otherwise. A call's figure is the whole call: GS's checks and lock, the
walk, every column.

| What | A call | Cycles a screen column |
| --- | --- | --- |
| 320 posts, h 8 | 14.9 ms | 476 |
| 320 posts, h 24 (far) | 21.9 ms | 700 |
| 320 posts, h 64 | 37.5 ms | 1,199 |
| **320 posts, h 128 (mid): a full view of walls** | **47.6 ms** | **1,521** |
| 320 posts, h 200 (the view's height) | 58.9 ms | 1,883 |
| 320 posts, h 400 (close, clipped to 200) | 50.9 ms | 1,627 |
| 160 posts 2 wide, h 128 | 42.7 ms | 1,365 |
| 80 posts 4 wide, h 128 | 40.3 ms | 1,288 |
| 320 posts, h 128, the surface not locked by the program | 47.8 ms | 1,528 |
| 320 posts, h 128, a frame in memory | 47.3 ms | 1,512 |
| 320 posts, h 400, a frame in memory | 50.7 ms | 1,620 |
| 320 posts, h 128, a frame in memory then `gst_upload` | 51.3 ms | 1,640 |
| `gst_upload` of the 64,000 bytes alone | 3.9 ms | |

- **What a column costs:** about 5 cycles a row and 8 or 9 a texel shown, as the code's instructions say, plus some 320
  cycles a post for the walk (its checks of the texture column, the clip, the lookup) and some 45 for each column's call into its scaler.
  Far away the walk is most of it; close up, the rows.
- **Wide posts** save the walk: a game whose neighbouring columns show the same texture column at the same height
  gives one post `w` wide.
- **A frame in memory** draws at the aperture's speed; its upload adds 3.9 ms.
- **The walls alone at mid distance take 48 ms**: some 21 frames a second before anything else. A game that wants 30
  or more needs the card's scaled-column command (G5c, when the card has it) or a smaller view.

## What it doesn't do, and why

These were chosen so the calls serve most games of the kind, not one; each says what a game that needs more uses.

- **Columns are centred on one row a set.** The scalers are made for the set's placement, the clip built in, so a
  horizon off the view's middle or a view in strips costs nothing a column. A game whose horizon moves (looking up
  and down, a view that bobs) would need a set for each place; its columns are G6's textured columns, which start at
  any row. A post placed at its own row (a road's objects) is G5b's.
- **One byte a pixel (`GS_I8`) and textures of bytes.** The OO-2's 320 × 200 game screens are I8; a `GS_RGB444` view
  would need scalers of 16-bit stores, which no game asks for yet.
- **One bank a view.** The scalers' stores go through the bank register. 320 × 200 fits; a larger frame (640 wide, or
  a 320 × 240 surface's last rows) is drawn as strips, a set for each bank's rows, placed in the whole view. A row
  that itself crosses a bank's line can't be a strip of its own.
- **Texture columns of 1-256 texels, heights to 512, views to 4,096.** Taller texture columns than any 320 × 200
  game draws are refused so a scaler's size stays bounded (at most 3 bytes a row and 5 a texel: under 3 KB), and so
  that one block of code always holds one.
- **No see-through texels.** Every row of a post is stored. Sprites and the weapon, with their transparent parts,
  are G5b's runs (`gsr_runs`), which enter the same scalers part way.
- **The card's path is later.** `GSR_CARD` returns `GS_E_UNSUPP`, and caps `GSC2_SCOL` stays 0, until the video card
  has its scaled-column command (V4, oo-2 issue 42) and OODOS's `VID_DRAW` takes it (G5c). The calls and records then
  draw by the card as they are.
