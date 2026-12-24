# OOGS sound: effects, music and streams

This part of the reference covers G4: sound (`gsn_`, `<gs/gsn.h>`, brought by `<gs.h>`), on the OO-2's sound card
through OODOS's sound group (the OODOS 2.x Programmer's Guide, chapter 9). The header says the same of each call,
beside its declaration; where the two differ, that is a fault to fix. The rules every call keeps are G1's
([reference.md](reference.md)): OOCC's calling convention, 0 or an error, records versioned by their length.

- [The card](#the-card)
- [How data moves on the OO-2](#how-data-moves-on-the-oo-2)
- [Effects](#effects)
- [Music](#music)
- [Streams](#streams)
- [The card's events, or the polled mode](#the-cards-events-or-the-polled-mode)
- [Errors](#errors)
- [What today's OODOS sets the limits of](#what-todays-oodos-sets-the-limits-of)

## The card

```c
struct gs_caps caps;

caps.len = sizeof caps;
gs_init(GS_VERSION, &caps);
if (caps.flags & GSC_SOUND)
    e = gsn_open();             /* GS_E_HELD: another program has the card */
...
gs_shutdown();                  /* the card given back with the rest */
```

**One program holds the card at a time** (the owner, 2026-12-21). `gsn_open` takes it (OODOS's `SND_OPEN`), as
OODOS's start left it: nothing playing, the volumes and the mix at unity, nothing loaded. While another program
holds it, `gsn_open` returns `GS_E_HELD`; a program run by the holder can't take it either. `gsn_close`, or
`gs_shutdown`, gives it back (`SND_CLOSE`): every sound stopped, the volumes, the mix and the EQ at unity, every sound
the program loaded freed. OODOS does the same at the program's end however it ends, Break and a fault included.

`gs_init` reads the card (`SND_INFO`, which any program may ask) into the caps:

| Field | What |
|---|---|
| `snd_iface` | OODOS's sound group's interface version (3 from OODOS 2.13: 256 sounds) |
| `snd_fw` | the card's firmware, major high, minor low |
| `snd_features` | its `FEATURES` low, `FEATURES2` high: `GSN_FT_TWOSID`, `GSN_FT_TUNES` (.sid tunes), `GSN_FT_DOC` (samples), `GSN_FT_PCM`, `GSN_FT_MP3`, `GSN_FT_MOD` |
| `snd_mem` | its store, in 64 KB units (128: 8 MB) |
| `snd_free` | the store's bytes free at `gs_init` |

and `GSC_SOUND` (`$1000`) in `flags` when a sound card is up. With none, `gsn_open` is `GS_E_NODEV`.

A **sound** (a sample, a piece of music or a stream) is a handle in the card's store, `$0100`-`$01FF`, chosen by OODOS:
the program's until `gsn_free`, `gsn_close` or its end. A program has 256 at once (`GS_E_FULL` past them).

`gsn_volume(left, right)` sets the master volumes, `gsn_mix(source, level)` one source's level (`GSN_SRC_TUNES`,
`_NOTES`, `_EFFECTS`, `_STREAMS`, `_BEEP`, `_MOD`), each 0-255 with 255 unity.

## How data moves on the OO-2

The sound card has no aperture: everything a program plays reaches the card by **DMA**, on the card's channel, and
GS's sound loads never copy a byte through the CPU. There are two ways in, and every GS load has both:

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

## Effects

```c
struct gsn_sample f = { sizeof f, GSN_SIGNED, 11025, 0, 0 };    /* signed, 11,025 Hz, no loop */
unsigned shot, v;

gsn_sample_fload(&f, fh, 0, &shot, 0);          /* the whole file */
gsn_play(shot, 255, 128, 0, 1, &v);             /* full volume, the middle, as recorded, priority 1 */
```

A **sample** is loaded once (`gsn_sample_load`, `gsn_sample_fload`) with its format, `struct gsn_sample`:

| Field | What |
|---|---|
| `len` | `sizeof(struct gsn_sample)` |
| `flags` | `GSN_SIGNED` 8-bit signed (else unsigned); `GSN_ZEROS` `$00` bytes kept as the chip's stop markers (else made `$01`) |
| `rate` | the rate it was recorded at, in Hz |
| `loop_start`, `loop_end` | its loop, `loop_end` a byte past it; `loop_end` 0: no loop, the sample plays once |

`gsn_play(sample, volume, pan, cents, priority, &voice)` plays it on one of the card's voices: `volume` 0-255, `pan`
0 left, 128 the middle, 255 right, `cents` a pitch offset (1,200 an octave up, negative down), `priority` 0-3. The
card gives a free voice, else takes the lowest-priority, oldest effect voice at or below the play's priority (that
one stops). A looped sample plays until `gsn_stop(voice)`; `gsn_stop(0)` stops every effect.

`gsn_playing(voice)` is 1 while the voice plays the sound `gsn_play` gave it, and 0 once the card has said it's done
or taken it for another play (its `VOICE_DONE` and `VOICE_STOLEN` events, as of the last poll), or after `gsn_stop`.
The card has no voice state to ask, so GS knows only what its events say:

- **after events were lost** (a full queue, or the events mode begun at `gsi_open`), a one-shot's voice reads 0, since
  its end may have been among them; a looped sample's reads 1 until `gsn_stop`;
- **in the polled mode** GS isn't told of an end: every voice reads 1 until `gsn_stop`, or until `gsn_play` gives
  the same voice to another sound. Don't wait on it there: `gsn_events()` says which mode GS is in.

GS gives each sample the card's effect of its handle's low byte, defined at the load (the sample at its rate, looped
if it has a loop), so a play is one command.

## Music

The card's music in the formats OODOS's sound group plays:

| Kind | What | Needs |
|---|---|---|
| `GSN_MOD` | an Amiga `.mod` file, whole: four channels, by the card's mixer | `GSN_FT_MOD` |
| `GSN_SID` | a `.sid` tune as it came, on the card's 6510 and SIDs | `GSN_FT_TUNES` |
| `GSN_NOTES` | a note block, the card's own (oo-2's `hw/design.md`, "The note block") | |

`gsn_music_load(kind, data, bytes, &m)` or `gsn_music_fload(kind, file, bytes, &m, &loaded)` loads one;
`gsn_music_play(m, flags, from)` plays it, the piece played last stopped first, whatever its kind: a MOD from position `from`, going round from its restart position with
`GSN_LOOP` (else to the song's end); a tune's song `from` (0 its start song), until stopped; a note block once. GS
plays one piece at a time: `gsn_music_pause`, `gsn_music_resume`, `gsn_music_stop` and `gsn_music_state` are the
piece `gsn_music_play` last started. `gsn_music_state` reads the card's status: `GSN_STOPPED`, `GSN_PLAYING`,
`GSN_PAUSED`, `GSN_ENDED`. `gsn_music_volume(level)` sets music's level in the mix: the tunes', the note blocks'
and the MOD's sources together.

## Streams

```c
struct gsn_stream f = { sizeof f, GSN_PCM, GSN_16BIT | GSN_STEREO, 22050, 0, 128 * 1024ul, 32 * 1024ul };
unsigned s;
uint32_t room, n;

gsn_stream_open(&f, &s);
for (;;) {                                      /* the game's frame loop */
    gsi_poll(&in);                              /* (or gsn_poll) the card's events read */
    if (left && gsn_stream_need(s, &room)) {    /* `left`: the file's bytes still to send */
        n = left < 32 * 1024ul ? left : 32 * 1024ul;
        if (!gsn_stream_ffeed(s, fh, n, 0))
            left -= n;
        if (!left)
            gsn_stream_end(s);                  /* the file's short last chunk sent: no more */
    }
    ...
}
```

A **stream** plays audio sent in chunks, for speech, long music or anything too long to load whole: raw PCM (8-bit
unsigned or 16-bit signed little-endian, mono or stereo) or MP3, into a ring in the card's store. `struct gsn_stream`:

| Field | What |
|---|---|
| `len` | `sizeof(struct gsn_stream)` |
| `codec` | `GSN_PCM` or `GSN_MP3` |
| `format` | `GSN_STEREO`, `GSN_16BIT` |
| `rate` | frames a second |
| `prebuffer` | ms buffered before it plays (0: 500) |
| `ring` | the ring's bytes in the card's store: two chunks at least |
| `chunk` | the bytes the program sends a time (0: 32 KB) |

**The card asks for each chunk.** When its ring has room for a chunk, it sends its `NEED` event, which GS reads at
the next poll: `gsn_stream_need(s, &room)` is then 1, with the room in bytes, until a chunk is sent by
`gsn_stream_feed` (from memory) or `gsn_stream_ffeed` (from a file). Nothing is timed: a program that has nothing
else to do waits for the card with `gsn_wait(ms)`, asleep until an event comes. The card plays once the prebuffer
is in; `gsn_stream_end` says there is no more, and what is in plays out (`gsn_stream_state` then `GSN_ST_ENDED`).
`gsn_stream_pause`, `gsn_stream_resume` and `gsn_stream_close` do as they say. Two streams may be open at once.

## The card's events, or the polled mode

The card says what happens (a voice done, a stream's need, a tune's or a MOD's end) by events in OODOS's input
queue, which comes with the input device. **GS never takes the input device for sound** (the owner, 2026-12-23): it
has one owner at a time, so taking it for sound would refuse every other program's input, a program the holder runs
among them. So GS has two modes, and `gsn_events()` says which it is in:

- **The events mode,** while the program has the input device open (`gsi_open`, before or after `gsn_open`): the
  card's events come through it (`INK_SOUND`). GS reads them at every `gsi_poll`, `gsn_poll` and `gsn_wait`, so a game
  that polls input once a frame needs nothing more; one that doesn't calls `gsn_poll`. `gsn_wait` sleeps until one
  comes. They are kept for `gsi_event` too, as kind `GSI_EV_SOUND`: cast it to `struct gsn_event`, whose `event` is
  the card's kind (`GSN_EV_VOICE_DONE`, `GSN_EV_NEED`, `GSN_EV_MOD_ENDED` and the rest) and `data` its first 8 bytes,
  as the Programmer's Guide's chapter 9 lists them. A program that wants the events but not the keys opens the device
  with `gsi_open(GSI_SHARE)`: no kinds of its own, and the console keeps its keys.
- **The polled mode,** while it hasn't: no events. At each `gsn_poll` (and `gsn_wait`, which sleeps its time first) GS
  reads each open stream's state from the card, so `gsn_stream_need` works the same; `gsn_playing` is as
  [above](#effects) says.

**Moving between them loses no stream's need.** `gsi_close` reads the card's events waiting before it gives the
device back; `gsi_open` (OODOS drops what the card had before its events are turned on) reads each stream's state
from the card. If events are lost to a full queue, GS reads each stream's state from the card too.

**The input area changes only at `gsi_poll`,** as G1 has it, though `gsn_poll`, `gsn_wait` and `gsn_play` read the
events waiting: the card's go to GS's sound at once, and the rest (with the card's, for `gsi_event`) wait for the
next `gsi_poll`, up to 64 of them, OODOS's queue's size; more than that is a loss, as a full queue is.

## Errors

GS's own: `GS_E_HELD` (`$85`, `gsn_open`: another program holds the card), `GS_E_STATE` (GS doesn't hold the card,
or holds it already; no music played), `GS_E_INIT`, `GS_E_BADARG` (a record's `len`, a handle of the wrong kind, a
value out of range; a file handle of 0). The rest are OODOS's, as it gives them: `GS_E_NODEV` (no sound card), `GS_E_FULL` (256 sounds),
`GS_E_NOMEM` (the store full, or a stream's ring), `GS_E_BADARG` (data the card can't parse), `GS_E_BUSY` (the SIDs a
tune needs held by note music), `GS_E_UNSUPP`, `GS_E_IO`, and for a load from a file the file's: `GS_E_NOTFOUND`
(not open), `GS_E_ISDIR`, `GS_E_IO`, `GS_E_BADARG` (no bytes from the position, or a length past the end). A load
that fails part way frees what it would have made.

## What today's OODOS sets the limits of

- **The events need the program's input device.** It is the main screen's and the USB card's: a program on COM1's
  terminal, or on a machine with no USB card, is in the polled mode.
- **A chunk a call.** OODOS feeds no stream from a file on its own at the card's `NEED` (a later OODOS addition): the
  program sends each chunk.
- **One load at a time.** OODOS's loads from files share one buffer, so a sound load and a video `VID_FLOAD` take turns.
