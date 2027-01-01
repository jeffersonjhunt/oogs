# OOGS game rendering: scaled columns

This part of the reference covers G5a and G5b: scaled columns and runs drawn in software (`gsr_`, `<gs/gsr.h>`, brought by `<gs.h>`).
The header says the same of each call, beside its declaration; where the two differ, that is a fault to fix. The rules
every call keeps are G1's ([reference.md](reference.md)).

- [What it is for](#what-it-is-for)
- [The calls](#the-calls)
- [The pixel rule](#the-pixel-rule)
- [Runs: sprites, overlays, anything see-through](#runs-sprites-overlays-anything-see-through)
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
  height. A picture with see-through parts, or placed at its own row (a pseudo-3D road's objects, each on the road at
  its distance), is drawn by runs (`gsr_runs`): each carries its own top row.
- **Anything see-through, drawn by columns:** a sprite, a weapon or a cockpit over the view, a tree's leaves. A
  column of the picture is one or more runs, each a span of its opaque texels, scaled as the whole column would be;
  the pixels between runs are left as they were.

GS draws a whole frame's list of posts in one call, `gsr_cols`. A post is `w` screen columns from `x`, each showing the
same texture column at height `h`; the list is walked in assembly and each column drawn by straight code made for its
height (a *scaler*), so a program pays for no call a column. A post may hang off either edge of the view.

Use it when a frame is mostly vertical texture runs. It isn't the tool for floors and ceilings (spans), or for walls
whose horizon moves from frame to frame at speed (a set's walls are centred on one row: runs can draw them placed, at
a run's cost, and G6's textured columns are the tool for it).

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
| `gsr_cols_at(set, t, c, n, addr, &posts)` | the same, from a job: into the view at `addr`, no surface locked ([From a job](#from-a-job-gsr_cols_at)) |
| `gsr_path(path)` | `GSR_AUTO` (from `gs_init`), `GSR_SOFT`, or `GSR_CARD` (`GS_E_UNSUPP` until a card has the command) |
| `gsr_runs(set, t, r, n)` | runs `r[0]` to `r[n - 1]` drawn, in order: parts of posts, each placed by its own top row or the set's ([Runs](#runs-sprites-overlays-anything-see-through)) |
| `gsr_col_ref(dest, pitch, tex, texh, h, vh, rule, row0)` | one column by the pixel rule, in plain C: the rule's statement and the tests' oracle |
| `gsr_run_ref(dest, pitch, tex, texh, h, vh, top, t0, t1, y0, y1)` | one run by the same rule, in plain C |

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

## Runs: sprites, overlays, anything see-through

```c
struct gsr_run r[...];          /* a list, as gsr_col's */
r[i].x = x;  r[i].w = 1;  r[i].h = height;  r[i].tex = column * 64ul;   /* as a post's */
r[i].t0 = 10;  r[i].t1 = 40;    /* texels 10 to 39 of the column: an opaque span */
r[i].top = GSR_TOP_SET;         /* centred as the set's walls are; or any view row: r[i].top = foot - height */
r[i].y0 = 0;  r[i].y1 = 200;    /* the view's rows it may write: here all of a 200-row view's */
gsr_runs(set, tex, r, n);
```

`struct gsr_run` is 20 bytes: a `gsr_col` (`x`, `w`, `h`, `tex`), then `uint16_t t0, t1` and `int16_t top, y0, y1`. Like
`gsr_col` it has no `len`: it is a list's element, and the call's `n` gives the list; a different kind of run would be
a different call. A run draws the rows texels `t0` to `t1 - 1` take in the whole post of height `h`: post rows
`(t0 × h) / texh` to `(t1 × h) / texh - 1`, at the view's rows `top + row`, by the pixel rule's texel for each row.
So two runs `t0..t1` and `t1..t2` of one post meet with no gap and no overlap, and a run `0..texh` at `GSR_TOP_SET`
is the post `gsr_cols` draws. Only the view's columns and its rows `y0` to `y1 - 1` are written: a run may start
above the view or end below it, and hang off either side.

- **Placement.** `top` is the post's top row in the view, signed: a sprite standing on the floor at the horizon is
  `GSR_TOP_SET` (centred as the set's walls are); an object on a road line, a sprite at any height, a weapon at the
  view's bottom (`top = view height - h`) give their own. `GSR_TOP_SET` is −32,768, no row a game draws at.
- **Clipped to rows.** `y0` and `y1` are the view's rows a run may write, each taken to the view (below 0 as 0, past
  its height as its height), so `0` and the view's height clip nothing. A sprite behind a low wall gives the wall's
  top row as `y1`; one seen over a sill gives the row after the sill as `y0`; a window gives both. The rows clipped
  away cost nothing, and a clip may fall anywhere, inside one texel's rows too.
- **Several runs a column.** A sprite's column with see-through gaps is a run for each opaque span; runs are drawn
  in order, a later over an earlier, as posts are.
- **See-through is by runs, not by a texel value.** A transparent texel value would cost a test at every pixel of
  every post, walls too; a run costs once for a span. A game that has its pictures with a transparent value turns
  each column into its spans once, when it loads them.
- **The same scalers.** A run enters its height's scaler at its first row's store, with Y and A loaded with that
  row's texel, and leaves at an `RTL` written for the call over the first byte of the row after its last, put back
  after. The stores land on the run's rows by the bank register and X (the view's address plus the run's row offset,
  less the scaler's own operand for that row): no other code is made, and `gsr_cols` is as it was.
- **Run tables.** The first run of a height also makes that height's run table, in the set's blocks: 10 bytes of
  header, each texel's first row (a word each, `texh + 1`), each of the post's rows' texels (a byte, `h`), and each
  of the scaler's rows' code offsets (a word, its rows + 1): 10 + 2 (texh + 1) + h + 2 (rows + 1) bytes. The first
  `gsr_runs` on a set also takes 4 bytes for each even height (1 KB at `hmax` 512) and the view's row offsets (2
  bytes a row and one more). `gsr_info`'s `tables` and `table_bytes` say how many and how much; `gsr_close` frees
  them. The memory they take is in *How much, at the largest view*, below.
- **Split at the scaler's rows; the plain way for the rest.** A scaler holds only the rows the set's placement shows
  (a post taller than the view keeps its middle). A run whose rows go past those (a tall post placed off the set's
  centring) draws the rows the scaler has through it and only the rest, above them or below, a row at a time from its
  run table: the same pixels, the rest at some 55 cycles a pixel rather than 5 to 13.

**Errors** as `gsr_cols`'s, and `GS_E_BADARG` for `t0` over `t1` or `t1` over the set's `texh` (the runs before
drawn, none after, `gsr_info`'s `posts` the runs before). `t0` = `t1` draws nothing.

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

## From a job: gsr_cols_at

`gsr_cols` locks its surface and unlocks it (`gss_lock`'s plain counts and stamps) and writes the set's `posts`, so it
is the main thread's alone. **`gsr_cols_at(set, t, c, n, addr, &posts)`** is the form a part of a job may call
([jobs.md](jobs.md)): the same posts and pixels, into the view whose top left is at `addr`, the posts walked in
`*posts` (as `gsr_info`'s `posts` says them). It locks no surface, touches no surface table, and writes no field of
the set but its table of scalers, so 8 parts on two CPUs may draw one view at once, each its own columns.

- **`addr`:** for a set on a surface, the surface's address as the main thread locked it (before `gsj_go`, unlocked
  after `gsj_wait`) plus the view's `y0 * pitch + x0`; for a set on a frame in memory, that frame's view, or another
  frame of the same pitch (a second buffer). The view from `addr` must lie in one bank (`GS_E_BADARG`).
- **A height not made yet** is made under one lock (`gs__mklk`), and the maker looks at the entry again under it, so
  two parts that meet a new height together make it once; the walk reads an entry's bank first and its address only
  once the bank isn't 0, and the maker writes the bank last, so a part on the other CPU never enters a half-made
  scaler. A program that makes every height at load time (below) never takes the lock.
- **Errors** as `gsr_cols`'s, and `GS_E_BADARG` for `addr` 0, past 24 bits, or a view from it that crosses a bank;
  never `GS_E_STATE` (it has no surface to check).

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
Each scaler is placed whole in one block, so each lies within one bank; run tables go in the same blocks. `gsr_close`
frees all of it (`MEM_FREE`), and `gs_shutdown` closes every set; `gsr_info` says what a set holds now.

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

**Runs add their run tables**, one a height drawn as runs (10 + 2 (texh + 1) + h + 2 (rows + 1) bytes), and, once a
set, the table of them and the view's row offsets (1 KB at `hmax` 512, and 402 bytes at 200 rows). Every even height
to 512 as runs, worked out from that size (the tables go in the same blocks as the code, so the blocks held grow by
about as much):

| View height | texh | Run tables | Bytes | With the scalers' code |
| --- | --- | --- | --- | --- |
| 200 | 64 | 256 | 184,744 bytes | 344,970 bytes |
| 200 | 128 | 256 | 217,512 bytes | 408,733 bytes |
| 200 | 32 | 256 | 168,360 bytes | 311,557 bytes |
| 120 | 64 | 256 | 156,504 bytes | 265,385 bytes |

A game that draws both posts and runs at every height plans for both figures: at 320 × 200 and `texh` 64, some
345 KB, not the scalers' 160 KB alone.

## The times measured

On the emulated OO-2 at 10.23 MHz, on 2026-12-25, OODOS 2.14 (oodos at oogs's `OODOS_PIN` of that day, 40c7d0a8),
by GSR.816's `bench` (`OODOS_MEASURE=1 build/oodos-<OODOS_PIN>-ooe-<ci/ooe-6502.pin's first 12>-build/test_gs_render`,
[test/README.md](../test/README.md)). The pin has moved since, and so has `gsr_cols`' walk (oogs issue 19: the
texture's bank read once a call); the figures have not been taken again. Each figure is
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

**Runs**, by the same measurement (320 runs a call, one column each, into the locked back buffer; the posts' figures
above are the same heights drawn whole by `gsr_cols`):

| What | A call | Cycles a run |
| --- | --- | --- |
| 320 runs, h 24, texels 0-64 | 40.8 ms | 1,304 |
| 320 runs, h 64, texels 0-64 | 56.4 ms | 1,803 |
| **320 runs, h 128, texels 0-64** | **66.4 ms** | **2,122** |
| 320 runs, h 128, texels 16-48 (half the post) | 51.3 ms | 1,640 |
| 320 runs, h 128, texels 28-36 (an eighth) | 37.7 ms | 1,205 |
| 320 runs, h 200, texels 0-64 | 77.7 ms | 2,483 |
| 320 runs, h 128, placed off the set's centring (top 20) | 67.0 ms | 2,141 |
| 320 runs, h 400, top −150: 150 rows through the scaler, 50 the plain way | 154.0 ms | 4,922 |
| 320 runs, h 400, top −320: 80 rows, all the plain way | 165.8 ms | 5,299 |
| one object of 60 columns, h 400, top −150 (split), a call | 29.3 ms | 4,994 |
| **20 sprites of 64 columns at h 128, two runs a column, a call each** | **347.6 ms** | **1,389** (2,777 a column) |

- **A run costs some 600 cycles more than a post's walk:** t0 and t1 checked, the rows taken from the run
  table and clipped to `y0` and `y1`, and the entry worked out and the `RTL` written and put back (none when the run
  ends at the scaler's last row). What a run of the last run's height, top or post needs is kept from it: the second
  run of a sprite's column costs least. A placed run costs what a centred one does.
- **The rest of a split run, the plain way, is some 50 cycles a pixel**, against 5 to 13 through a scaler: a post
  taller than the view placed off the set's centring (an object close up on a road line) draws most of its rows
  through the scaler and only those past the scaler's the plain way.
- **20 sprites of 64 columns at mid distance take 348 ms**: runs suit a few sprites a frame, an overlay, or a weapon,
  not a crowd. The per-run cost is the walk's, not the scalers'.

## What it doesn't do, and why

These were chosen so the calls serve most games of the kind, not one; each says what a game that needs more uses.

- **Columns are centred on one row a set.** The scalers are made for the set's placement, the clip built in, so a
  horizon off the view's middle or a view in strips costs nothing a column. A game whose horizon moves (looking up
  and down, a view that bobs) would need a set for each place; its columns are G6's textured columns, which start at
  any row. Runs (`gsr_runs`) carry their own top row, at a run's cost.
- **One byte a pixel (`GS_I8`) and textures of bytes.** The OO-2's 320 × 200 game screens are I8; a `GS_RGB444` view
  would need scalers of 16-bit stores, which no game asks for yet.
- **One bank a view.** The scalers' stores go through the bank register. 320 × 200 fits; a larger frame (640 wide, or
  a 320 × 240 surface's last rows) is drawn as strips, a set for each bank's rows, placed in the whole view. A row
  that itself crosses a bank's line can't be a strip of its own.
- **Texture columns of 1-256 texels, heights to 512, views to 4,096.** Taller texture columns than any 320 × 200
  game draws are refused so a scaler's size stays bounded (at most 3 bytes a row and 5 a texel: under 3 KB), and so
  that one block of code always holds one.
- **No see-through texels in a post; no transparent texel value at all.** Every row of a post is stored. Pictures
  with see-through parts are runs (`gsr_runs`), a span of opaque texels each: a transparent value tested at every
  pixel would slow every post and every run.
- **The card's path is later.** `GSR_CARD` returns `GS_E_UNSUPP`, and caps `GSC2_SCOL` stays 0, until the video card
  has its scaled-column command (V4, oo-2 issue 42) and OODOS's `VID_DRAW` takes it (G5c). The calls and records then
  draw by the card as they are.
