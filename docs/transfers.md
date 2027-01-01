# OOGS transfers: DMA from memory and from files

This part of the reference covers G3: rectangles moved between a program's memory and a surface by DMA or through the
aperture, and surfaces loaded straight from files (`gst_`, `<gs/gst.h>`, brought by `<gs.h>`). It builds on G1's
surfaces ([reference.md](reference.md)), and says how G4's sounds reach the sound card too ([sound.md](sound.md)). The
header says the same of each call, beside its declaration; where the two differ, that is a fault to fix. The rules every
call keeps are G1's.

- [How data moves on the OO-2](#how-data-moves-on-the-oo-2)
- [From memory: gst_upload and gst_download](#from-memory-gst_upload-and-gst_download)
- [From a file: gst_fload and gst_fload_path](#from-a-file-gst_fload-and-gst_fload_path)
- [Sound's loads and streams: SND_LOAD and SND_FLOAD](#sounds-loads-and-streams-snd_load-and-snd_fload)
- [The times measured](#the-times-measured)

## How data moves on the OO-2

Bulk data on the OO-2 moves by DMA, not by the CPU. That is true of files as much as of video, and a game needs no
special call to get it.

**Reading a file into memory is DMA from end to end.** `FS_READ` (OODOS's file read) works in two steps:

1. Channel 0 moves the sectors from the SD card into OODOS's sector cache, 256 KB.
2. Channel 3 moves them from the cache into the program's memory.

On OOFS, and on CP/M images but the skewed ones, the CPU never copies a whole sector. Only part of a sector is
copied by the CPU: the bytes before the first whole sector of a read, or after its last. Read at a multiple of 512
bytes, in multiples of 512, and nothing is copied by the CPU. (On a CP/M image whose sectors are skewed, `apple-do`,
the CPU copies every sector.)

What a read costs is mostly **the calls**: each `FS_READ` costs about 2 ms of the machine's time before its first
byte moves. So read in large pieces:

- a 64 KB file in two reads of 32 KB takes about 19 ms;
- in 4 KB reads, about 50 ms;
- in 512-byte reads, about 290 ms.

One `FS_READ` reaches up to 65,535 bytes. Its buffer must lie within one bank of the program's memory: a buffer that
crosses a bank is refused (`E_BADARG`) and nothing is read. A `MEM_ALLOC` block made with `MAF_BANK` starts on a
bank, so 64 KB of it reads in two calls of 32 KB.

The call is OOCC's `<oodos.h>`: `oodos_callp(FS_READ, &rw)`, with `struct oodos_fs_rw` (`len`, `handle`, `buf`,
`count`, `done`) and a handle from `FS_OPEN` (`struct oodos_fs_open`):

```c
#include <oodos.h>

/* A 64 KB level into a block on a bank's start, by two reads of 32 KB: DMA from the card to the block. */
unsigned load_level(const char *path, unsigned long *level)
{
    struct oodos_mem_alloc mb = { sizeof mb, MAF_BANK, 256, 0 };    /* 256 pages: 64 KB */
    struct oodos_fs_open op;
    struct oodos_fs_rw rw;
    unsigned e, fh, i;

    if ((e = oodos_callp(MEM_ALLOC, &mb)) != 0)
        return e;
    *level = (unsigned long)oodos_x << 16 | oodos_a;            /* the block's address, as a number */
    op.len = sizeof op;
    op.mode = FSO_READ;
    op.path = path;
    if ((e = oodos_callp(FS_OPEN, &op)) != 0)
        return e;
    fh = oodos_a;
    for (i = 0; i < 2 && !e; ++i) {
        rw.len = sizeof rw;
        rw.handle = fh;
        rw.buf = (void *)(*level + i * 32768ul);                  /* each read within the block's one bank */
        rw.count = 32768u;
        rw.done = 0;
        e = oodos_callp(FS_READ, &rw);
        if (!e && rw.done != 32768u)
            e = E_BADARG;                                         /* (the file was short) */
    }
    oodos_call(FS_CLOSE, fh);
    return e;
}
```

**C's `open()` and `read()` are there** (oocc issue 174, in OOCC from 1.13.0; GS's minimum is later): a file's
`read()` is one `FS_READ`, DMA as above.

**C's `fread()`, for small requests, copies through its stream's buffer.** A request smaller than the stream's buffer
(2 KB) is read into that buffer and copied from it by the CPU. A request at least that large, or one across a bank,
goes straight into the program's memory (oocc issue 177, in OOCC from 1.13.0). The 133 ms for 64 KB in the table
below was measured with OOCC 1.11.0, before that, when `fread()` copied every byte; it has not been measured again.
For bulk data the program reads itself (levels, maps), `FS_READ` into a large buffer, as above, is the measured way;
pictures and sounds bound for a card can go there from the file without it (below).

**Loading straight to the video card.** Data on its way to the card needn't pass through the program at all:

- **From a file:** `VID_FLOAD`, and GS's `gst_fload` over it. OODOS reads the file into a 4 KB buffer of its own and
  moves each piece to the card by DMA. The program needs no memory for it, so a surface larger than all of the
  program's free memory loads all the same.
- **From memory:** `VID_WRITE` (OODOS 2.14), and GS's `gst_upload` over it. A rectangle in the program's memory goes
  to the card by DMA, at about 4 ms for 64 KB. `VID_READ` and `gst_download` move a rectangle back the same way.
- **Through the aperture:** the CPU stores each byte into the card's memory, mapped at `$F00000`. This takes about
  104 ms for 64 KB. Use it for small or scattered changes, and for drawing pixel by pixel into a locked surface.

**Loading straight to the sound card.** The same holds for sound: a sample, a piece of music or a stream's chunk goes
from a file to the card by `SND_FLOAD` (GS's `gsn_sample_fload`, `gsn_music_fload`, `gsn_stream_ffeed`), never through
the program's memory, or from memory by `SND_LOAD`
([Sound's loads and streams](#sounds-loads-and-streams-snd_load-and-snd_fload)).

**Which to use when:**

| The job | Use | 64 KB takes |
|---|---|---|
| A picture, a sheet or a screen from a file, saved in the surface's layout | `gst_fload` / `gst_fload_path` | about 57 ms (cached file), 140 ms (first read) |
| The same, when the program has memory to spare and wants it fastest | `FS_READ` into memory (large reads), then `gst_upload` | about 23 ms (cached); about 109 ms on a first read (105 ms to read, then 4 ms) |
| A frame drawn in the program's memory (DOOM's way) | `gst_upload`: DMA | about 4 ms |
| A sound from a file: a sample, a MOD, a stream's chunks | `gsn_sample_fload`, `gsn_music_fload`, `gsn_stream_ffeed` | |
| Data the program reads itself (a level, a map) | `FS_READ` in large reads | about 19 ms |
| Small changes, a few rows, pixel work | a locked surface (`gss_lock`) and plain stores, or `gst_upload` (GS picks the aperture for small ones) | |
| A tile or sprite cut from a wider picture in memory (an atlas) | `gst_upload` with the picture's pitch: GS uses the aperture for rows under 384 bytes | about 1.5 ms a 64 x 64 tile |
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
- the rectangle is large enough:
  - packed rows (`pitch` 0, or the row's bytes): `GST_DMA_MIN` (64) bytes or more in all, one call;
  - rows `pitch` apart, not packed: each row `GST_DMA_ROW_MIN` (384) bytes or more. GS then makes one call a row,
    about 0.5 ms each, against one lock for the whole rectangle by the aperture, so short rows go through the
    aperture: a 64 x 64 tile from a 256-wide atlas takes about 1.5 ms through the aperture and 4 ms by DMA;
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
set to the bytes loaded, and the file's position moves past them. After any error `*loaded` is 0.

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

A read error part way through is `GS_E_IO`. Some of the bytes are in the surface then, how many unknown (OODOS says
the count only on success, and `*loaded` is 0), and the file's position is wherever the reads stopped. A surface that
DMA moved, or a load or a transfer that failed, is out of the aperture after (`GSS_MAPPED` clear).

## Sound's loads and streams: SND_LOAD and SND_FLOAD


G4's sound ([sound.md](sound.md)) moves its bytes the same ways. The sound card has no aperture: everything a program
plays reaches the card by **DMA**, on the card's channel, and GS's sound loads never copy a byte through the CPU.
There are two ways in, and every GS load has both:

| From | GS's calls | OODOS's | What moves the bytes |
|---|---|---|---|
| the program's memory | `gsn_sample_load`, `gsn_music_load`, `gsn_stream_feed` | `SND_LOAD` | DMA from the program's buffer, anywhere in RAM below `$F00000` (it may cross banks) |
| a file the program has open | `gsn_sample_fload`, `gsn_music_fload`, `gsn_stream_ffeed` | `SND_FLOAD` | OODOS reads the file a piece at a time (4 KB) into a buffer of its own and moves each piece by DMA |

**Load from a file whenever the sound is on a disk.** `SND_FLOAD` is what makes a file load cheap: the program
doesn't read the file (no `FS_READ` into its own memory, no buffer of its own), and the sound may be larger than the
program's memory, since only OODOS's buffer holds any of it, a piece at a time. A sample, a MOD or a stream's chunk of
any size loads the same way, on any volume, OOFS or CP/M. The file handle is OODOS's (`FS_OPEN`'s), open for reading;
the load starts at the file's position and leaves it past the bytes loaded, so a stream's chunks can come from one
file, a call each:

```c
struct oodos_fs_open o = { sizeof o, FSO_READ, "SOUNDS:/SPEECH.RAW" };
struct oodos_fs_seek k = { sizeof k, 0, 0, FSS_END };
uint32_t room, left, n;

oodos_callp(FS_OPEN, &o);               /* the handle in oodos_a */
fh = oodos_a;
k.handle = fh;
oodos_callp(FS_SEEK, &k);               /* its length, in oodos_x and oodos_a */
left = (uint32_t)oodos_x << 16 | oodos_a;
k.whence = FSS_SET;
oodos_callp(FS_SEEK, &k);               /* and back to its start */
...
if (left && gsn_stream_need(s, &room)) {
    n = left < room ? left : room;      /* the last chunk: what remains */
    if (n > CHUNK)
        n = CHUNK;
    if (!gsn_stream_ffeed(s, fh, n, 0)) /* the next chunk, by DMA from the file */
        left -= n;
    if (!left)
        gsn_stream_end(s);
}
```

A chunk over the room the card said is refused (`GS_E_BADARG`) before OODOS is asked, and a load that fails leaves
the need standing, so the chunk can be sent again. **The file's position after a failure:** a load refused before a
byte is read (no bytes from the position, a length past the end, a handle not open) leaves it where it was; a read
error part way, or the card's refusal of what came, leaves it wherever the reads stopped, so seek back before trying
again.

A load from memory is for sound the program makes or changes itself, or has in memory already.

## The times measured

Measured on the emulated OO-2, in the machine's own time (its millisecond clock, at 10.23 MHz), on 2026-12-23: OODOS
at GS's `OODOS_PIN` of that day (oodos 40c7d0a8, after 2.14) and OOCC 1.11.0, the default kit. Both pins have moved
since (the Makefile has today's) and the figures have not been taken again. Each figure is for a 256 x 256 I8 surface, 64 KB, and averages 8 runs while the file is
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
| C's `fread()` (32 KB a call), OOCC 1.11.0 | | 133 ms |

Small packed rectangles, 256 calls of each size, each into a surface that GS keeps mapped
between calls. The time given is for one call.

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
`GST_DMA_MIN` is 64 because DMA is quicker from there on, for packed rectangles: one call.

Rows apart in memory (32 rows of each width from rows 2,048 bytes apart, 8 runs: one `VID_WRITE` a row by DMA, one
lock for all of it by the aperture), the time for one row:

| Bytes a row | By DMA | Through the aperture |
|---|---|---|
| 64 | 0.51 ms | 0.20 ms |
| 128 | 0.51 ms | 0.27 ms |
| 256 | 0.52 ms | 0.42 ms |
| 384 | 0.52 ms | 0.56 ms |
| 512 | 0.53 ms | 0.71 ms |
| 1,024 | 0.56 ms | 1.29 ms |

A 64 x 64 tile from rows 256 bytes apart: 31.9 ms by DMA, 11.8 ms through the aperture, for 8. `GST_DMA_ROW_MIN` is
384 because DMA is quicker for rows from there on. Both figures are GS's choice from this measurement, not a promise:
a later GS may move them.
