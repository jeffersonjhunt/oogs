# OOGS transfers: DMA from memory and from files

This part of the reference covers G3: rectangles moved between a program's memory and a surface by DMA or through
the aperture, and surfaces loaded straight from files (`gst_`, `<gs/gst.h>`, brought by `<gs.h>`). It builds on G1's
surfaces ([reference.md](reference.md)). The header says the same of each call, beside its declaration; where the two
differ, that is a fault to fix. The rules every call keeps are G1's.

- [How data moves on the OO-2](#how-data-moves-on-the-oo-2)
- [From memory: gst_upload and gst_download](#from-memory-gst_upload-and-gst_download)
- [From a file: gst_fload and gst_fload_path](#from-a-file-gst_fload-and-gst_fload_path)
- [The times measured](#the-times-measured)

## How data moves on the OO-2

Bulk data on the OO-2 moves by DMA, not by the CPU. That is true of files as much as of video, and a game needs no
special call to get it.

**Reading a file into memory is DMA from end to end.** `FS_READ` (OODOS's file read) works in two steps:

1. Channel 0 moves the sectors from the SD card into OODOS's sector cache, 256 KB.
2. Channel 3 moves them from the cache into the program's memory.

The CPU never copies a whole sector. Only part of a sector is copied by the CPU: the bytes before the first whole
sector of a read, or after its last. Read at a multiple of 512 bytes, in multiples of 512, and nothing is copied by
the CPU.

What a read costs is mostly **the calls**: each `FS_READ` costs about 2 ms of the machine's time before its first
byte moves. So read in large pieces:

- a 64 KB file in two reads of 32 KB takes about 19 ms;
- in 4 KB reads, about 50 ms;
- in 512-byte reads, about 290 ms.

One `FS_READ` reaches up to 65,535 bytes, within one bank of the program's memory.

**C's `fread()` is slower.** It reads into its stream's own buffer and then copies from that buffer into the
program's memory, so the CPU copies every byte, and it makes more, smaller reads: about 133 ms for the same 64 KB. For
bulk data (levels, pictures, sounds), call `FS_READ` (OOCC's `<oodos.h>`, `oodos_callp(FS_READ, &block)`) into a
large buffer. Keep `fread()` for small, scattered reads.

**Loading straight to the video card.** Data on its way to the card needn't pass through the program at all:

- **From a file:** `VID_FLOAD`, and GS's `gst_fload` over it. OODOS reads the file into a 4 KB buffer of its own and
  moves each piece to the card by DMA. The program needs no memory for it, so a surface larger than all of the
  program's free memory loads all the same.
- **From memory:** `VID_WRITE` (OODOS 2.14), and GS's `gst_upload` over it. A rectangle in the program's memory goes
  to the card by DMA, at about 4 ms for 64 KB. `VID_READ` and `gst_download` move a rectangle back the same way.
- **Through the aperture:** the CPU stores each byte into the card's memory, mapped at `$F00000`. This takes about
  104 ms for 64 KB. Use it for small or scattered changes, and for drawing pixel by pixel into a locked surface.

**Which to use when:**

| The job | Use | 64 KB takes |
|---|---|---|
| A picture, a sheet or a screen from a file, saved in the surface's layout | `gst_fload` / `gst_fload_path` | about 57 ms (cached file), 140 ms (first read) |
| The same, when the program has memory to spare and wants it fastest | `FS_READ` into memory (large reads), then `gst_upload` | about 23 ms (cached); about 109 ms on a first read (105 ms to read, then 4 ms) |
| A frame drawn in the program's memory (DOOM's way) | `gst_upload`: DMA | about 4 ms |
| Data the program reads itself (a level, a map) | `FS_READ` in large reads | about 19 ms |
| Small changes, a few rows, pixel work | a locked surface (`gss_lock`) and plain stores, or `gst_upload` (GS picks the aperture under 64 bytes) | |
| Anything else on the card | G2's draw commands (`gsl_`) | |

`VID_FLOAD` is slower than `FS_READ` followed by `VID_WRITE` today because it reads the file in 4 KB pieces, each its
own read and each paying a read's cost. For now, a program that has the memory gets the fastest load from
`FS_READ` in large pieces and then `gst_upload`. A program that has no memory to spare, or a surface larger than its
memory, uses `gst_fload`. GS's calls stay the same when OODOS makes `VID_FLOAD` faster.

The OS calls are OODOS's: the OODOS 2.x Programmer's Guide, chapter 5 (files: `FS_OPEN`, `FS_READ`, `FS_SEEK`) and
chapter 8 (video: "Loading from a file", `VID_FLOAD`; "Rectangles from memory", `VID_WRITE` and `VID_READ`).

## From memory: gst_upload and gst_download

`unsigned gst_upload(gss_surface *s, const struct gs_rect *r, const void *src, unsigned pitch)` and
`unsigned gst_download(gss_surface *s, const struct gs_rect *r, void *dst, unsigned pitch)` are G1's calls, unchanged
in what they take and give. G3 adds the DMA path under them.

GS's default (`GST_AUTO`) is DMA, by `VID_WRITE` or `VID_READ`, when all of these hold:

- OODOS has the calls (the video group's interface 6, OODOS 2.14: caps `GSC_RECT`);
- the rectangle is `GST_DMA_MIN` (64) bytes or more (each row so, when `pitch` isn't packed: GS makes one call a row
  then);
- the surface isn't locked: a DMA transfer takes the surface out of the aperture, which would end the address the
  program holds;
- the memory lies below the aperture (`$F00000`).

Otherwise the rectangle goes through the aperture, as in G1. On an older OODOS every rectangle goes through the
aperture. On a card that refuses rectangle transfers (`GS_E_UNSUPP`), GS falls back to the aperture and stays with it.

After a DMA transfer the surface is out of the aperture (`GSS_MAPPED` clear), and its next `gss_lock` maps it again.

`unsigned gst_path(unsigned path)` sets the path for every transfer after it, until `gs_shutdown` (`gs_init` starts
at `GST_AUTO`):

| `path` | The path |
|---|---|
| `GST_AUTO` | DMA where it can and the rectangle is large, else the aperture |
| `GST_APERTURE` | the aperture always: G1's path, for a program that measures one against the other |
| `GST_DMA` | DMA always, or an error: `GS_E_UNSUPP` without `GSC_RECT`, `GS_E_STATE` on a locked surface |

The memory is the program's own, as `VID_WRITE` needs it: its segments, `MEM_ALLOC` blocks, its stack. It may cross
banks.

## From a file: gst_fload and gst_fload_path

`unsigned gst_fload(gss_surface *s, unsigned file, uint32_t offset, uint32_t length, uint32_t *loaded)` loads
`length` bytes (0: the rest of the file) into surface `s`. They come from `file`, a handle the program has open for
reading, starting at the file's position, and go to `offset` bytes from the surface's start. `*loaded` (may be 0) is
set to the bytes loaded, and the file's position moves past them.

`unsigned gst_fload_path(gss_surface *s, const char *path, uint32_t at, uint32_t offset, uint32_t length, uint32_t
*loaded)` does the same from a file named by its path. GS opens the file, starts at byte `at`, loads, and closes the
file whatever happened.

```c
gss_surface *title, *sheet;
uint32_t n;

gss_alloc(640, 480, GS_I8, 0, &title);
gss_alloc(256, 256, GS_I8, 0, &sheet);
gst_fload_path(title, "GAME:/TITLE.I8", 0, 0, 0, &n);        /* the whole picture: 307,200 bytes */
gst_fload_path(sheet, "GAME:/WALLS.I8", 8192, 64ul * sheet->pitch, 4096, &n);   /* 4 KB of rows at row 64 */
```

**Bytes, not rectangles.** `VID_FLOAD` copies the file's bytes into the surface's memory exactly as they are. The
surface's memory is its rows, each `s->pitch` bytes (never padded), top first, in its format. So:

- a whole surface is a file of `s->bytes` bytes, saved row by row;
- a run of rows starts at offset `y * s->pitch`;
- a sheet of pictures (sprites, tiles) loads in one call only if its file has the surface's width and format. G7's
  asset format will settle how sheets are kept.

The surface must not be locked (`GS_E_STATE`), because the load takes it out of the aperture as a draw command does.
`GSS_MAPPED` is clear after the load.

**Errors.** Each of these is refused before any byte moves, and the file's position is left where it was:

| The case | The error |
|---|---|
| a handle not open | `GS_E_NOTFOUND` |
| no bytes at the file's position, or `length` past the file's end | `GS_E_BADARG` |
| `offset` and `length` past the surface's end | `GS_E_BADARG` |
| the rest of the file (`length` 0) past the surface's end | `GS_E_BADARG` |
| a folder's handle | `GS_E_ISDIR` |
| no file at the path (`gst_fload_path`) | `GS_E_NOTFOUND`, or `FS_OPEN`'s other errors |

A read error part way through is `GS_E_IO`, and the bytes that came before it are in the surface.

## The times measured

Measured on the emulated OO-2, in the machine's own time (its millisecond clock, at 10.23 MHz): OODOS at GS's
`OODOS_PIN`, the default kit. Each figure is for a 256 x 256 I8 surface, 64 KB, and averages 8 runs while the file is
in OODOS's sector cache. "First read" is a single run with the file not yet cached. These are measurements, reported
and not pinned. `test_xfer.cpp`'s measurement prints them (`OODOS_MEASURE=1`).

| How | First read | Cached |
|---|---|---|
| `gst_fload`: `VID_FLOAD`, file to card | 140 ms | 56.5 ms |
| `FS_READ` (two reads of 32 KB) into memory | 105 ms | 19.4 ms |
| `FS_READ` (32 KB), then `gst_upload` by DMA | | 23.4 ms |
| `FS_READ` (32 KB), then `gst_upload` through the aperture | | 123 ms |
| `gst_upload` by DMA alone (`VID_WRITE`) | | 3.9 ms |
| `gst_upload` through the aperture alone | | 103.6 ms |
| `FS_READ` in 4 KB reads | | 49.6 ms |
| `FS_READ` in 512-byte reads | | 293 ms |
| C's `fread()` (32 KB a call) | | 133 ms |

The table below shows small rectangles, 256 calls of each size, each into a surface that GS keeps mapped between
calls. The time given is for one call.

| Bytes | By DMA | Through the aperture |
|---|---|---|
| 16 | 0.70 ms | 0.67 ms |
| 64 | 0.70 ms | 0.72 ms |
| 128 | 0.70 ms | 0.80 ms |
| 256 | 0.71 ms | 0.94 ms |
| 512 | 0.72 ms | 1.31 ms |
| 1,024 | 0.75 ms | 2.06 ms |

Most of a small transfer's time is the call itself. For the aperture path, that includes the `VID_MAP` that
`gss_lock` makes. A program that holds its own lock and stores the bytes itself pays only for the stores.
`GST_DMA_MIN` is 64 because DMA is quicker from there on.
