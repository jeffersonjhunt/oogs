/* gs/gsn.h: OOGS's sound, prefix gsn_. Included by gs.h.
 *
 * Sound on the OO-2's sound card, over OODOS's sound group (the OODOS 2.x Programmer's Guide, chapter 9): effects,
 * music and streams, their bytes loaded by DMA, from the program's memory or from a file it has open.
 *
 * - **One program holds the card at a time** (the owner, 2026-12-21): gsn_open takes it, gsn_close or gs_shutdown
 *   gives it back, and OODOS does the same at the program's end however it ends. If another program holds it,
 *   gsn_open is GS_E_HELD.
 * - **A sound** (a sample, a piece of music, a stream) is a handle in the card's store, $0100-$01FF, OODOS's: the
 *   program's until gsn_free, gsn_close or its end. The card holds 8 MB, far more than a program's memory.
 * - **Loads go by DMA.** From memory, OODOS's SND_LOAD moves the bytes (they may cross banks). From a file, OODOS's
 *   SND_FLOAD reads it a piece at a time into a buffer of its own and moves each piece to the card, so a sample, a
 *   MOD or a stream's chunk larger than the program's memory loads as easily as a small one: the `_fload` calls.
 *   docs/transfers.md, "Sound's loads and streams", says which to use.
 * - **Two modes, by the input device** (the owner, 2026-12-23). GS never takes the input device for sound: it has
 *   one owner at a time, and taking it would refuse every other program's input. While the program has it open
 *   (gsi_open), the card's events come through it (INK_SOUND): a voice done, a stream's need for data, music's end,
 *   read at every gsi_poll, gsn_poll and gsn_wait, never by the clock, and kept for gsi_event as well (GSI_EV_SOUND,
 *   laid out as gsn_event). While it hasn't, GS is in the **polled mode**: gsn_poll reads each stream's state from
 *   the card instead. gsn_events says which. Moving between them (gsi_open, gsi_close) loses no stream's need.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSN_H
#define GS_GSN_H

#include <stdint.h>

/* ---- the card ---------------------------------------------------------------------------------------------------- */

/* Take the sound card (OODOS's SND_OPEN), as OODOS's start left it: nothing playing, the volumes at unity, no
 * sounds. The card's events come through the input device if the program has it open, now or later (gsi_open);
 * else GS is in the polled mode. Errors: GS_E_INIT, GS_E_STATE (GS holds it already), GS_E_NODEV (no sound card: caps GSC_SOUND clear), GS_E_HELD
 * (another program holds it: OODOS's E_BUSY). */
unsigned gsn_open(void);

/* Give it back (OODOS's SND_CLOSE): every sound stopped, the volumes and the mix at unity, every sound freed.
 * gs_shutdown does it too. GS_E_STATE if GS doesn't hold it. */
unsigned gsn_close(void);

/* Read the card's events now: the voices done, the streams' needs, music's end. gsi_poll does the same; a program
 * that doesn't poll input calls this once a frame. In the polled mode, reads each open stream's state from the card
 * instead. GS_E_STATE if GS doesn't hold the card. (The input area and gsi_event change only at gsi_poll: input
 * read here waits for it.) */
unsigned gsn_poll(void);

/* Wait, asleep, until the card (or the input device) has an event, or `ms` milliseconds pass; then gsn_poll. In the
 * polled mode, or before OODOS's IN_WAIT (caps GSC_INWAIT), it sleeps `ms` and polls. */
unsigned gsn_wait(unsigned ms);

/* 1 if the card's events come (GS holds the card and the program has the input device open), 0 in the polled
 * mode or without the card. */
unsigned gsn_events(void);

/* The master volumes, left and right, 0-255 (255 unity): the card's VOLUME. */
unsigned gsn_volume(unsigned left, unsigned right);

/* One source's level in the mix, 0-255 (255 unity): the card's MIX. */
unsigned gsn_mix(unsigned source, unsigned level);
#define GSN_SRC_TUNES   0u /* .sid tunes */
#define GSN_SRC_NOTES   1u /* note blocks */
#define GSN_SRC_EFFECTS 2u /* effects: gsn_play's */
#define GSN_SRC_STREAMS 3u
#define GSN_SRC_BEEP    4u
#define GSN_SRC_MOD     5u

/* Free a sound: a sample, a piece of music or a stream, stopped first if it plays (OODOS's SND_FREE). */
unsigned gsn_free(unsigned sound);

/* caps.snd_features: the card's FEATURES (low byte) and FEATURES2 (high) */
#define GSN_FT_TWOSID 0x0001u /* two SIDs */
#define GSN_FT_TUNES  0x0002u /* .sid tunes (GSN_SID) */
#define GSN_FT_DOC    0x0004u /* samples: effects */
#define GSN_FT_PCM    0x0008u /* PCM streams */
#define GSN_FT_MP3    0x0010u /* MP3 streams */
#define GSN_FT_MOD    0x0800u /* MOD playback (GSN_MOD) */

/* ---- effects ----------------------------------------------------------------------------------------------------
 * A sample is loaded once and played as often as wanted, each play on a voice the card gives: a free one, else the
 * lowest-priority, oldest effect voice at or below the play's priority, which is stolen. */

/* A sample's format. Versioned by its length, as every GS record. */
struct gsn_sample {
    uint16_t len;        /* sizeof(struct gsn_sample) as the program was built */
    uint16_t flags;      /* GSN_SIGNED, GSN_ZEROS */
    uint16_t rate;       /* the rate it was recorded at, in Hz */
    uint32_t loop_start; /* the loop's first byte */
    uint32_t loop_end;   /* its end, a byte past it: 0 no loop (the sample plays once) */
};
#define GSN_SIGNED 0x0001u /* 8-bit signed (else unsigned) */
#define GSN_ZEROS  0x0002u /* $00 bytes kept as the chip's stop markers (else made $01) */

/* A sample of `bytes` bytes from memory (anywhere in RAM; they may cross banks), loaded by DMA (OODOS's SND_LOAD):
 * *sample its handle. Errors: GS_E_STATE (the card not held), GS_E_BADARG (len, a length of 0, a loop past the
 * end), OODOS's (GS_E_FULL 256 sounds, GS_E_NOMEM the store full). */
unsigned gsn_sample_load(const struct gsn_sample *fmt, const void *data, uint32_t bytes, unsigned *sample);

/* The same from a file the program has open for reading (OODOS's FS_OPEN handle), by DMA through OODOS's buffer
 * (SND_FLOAD): `bytes` from the file's position, 0 for the rest of the file; *loaded (may be 0) the bytes loaded,
 * and the file's position past them. The sample may be larger than the program's memory. Errors: gsn_sample_load's
 * (the loop checked against `bytes` when it isn't 0), GS_E_BADARG (handle 0), and the file's: GS_E_NOTFOUND (not
 * open), GS_E_ISDIR, GS_E_BADARG (no bytes there, or a length past the end), refused before a byte is read, the
 * file's position where it was; GS_E_IO (a read error part way) or the card's refusal of what came, the sound not
 * made and the file's position wherever the reads stopped. */
unsigned gsn_sample_fload(const struct gsn_sample *fmt, unsigned file, uint32_t bytes, unsigned *sample,
                          uint32_t *loaded);

/* Play a sample on a voice: `volume` 0-255, `pan` 0 left, 128 the middle, 255 right, `cents` a pitch offset (signed;
 * 1,200 an octave up), `priority` 0-3. *voice (may be 0) the voice, 1-255, until gsn_playing says it's done. A
 * looped sample plays until gsn_stop. Errors: GS_E_STATE, GS_E_BADARG (not a sample, a value out of range), OODOS's
 * (the card's refusal when no voice can be had). */
unsigned gsn_play(unsigned sample, unsigned volume, unsigned pan, int cents, unsigned priority, unsigned *voice);

/* Stop a voice, or with 0 every effect's (the card's VOICE_STOP). */
unsigned gsn_stop(unsigned voice);

/* Whether a voice gsn_play gave still plays its sound: 1, or 0 once the card has said it's done or taken it for
 * another play (as of the last poll), or after gsn_stop. The card has no voice state to ask, so GS knows only what
 * its events say:
 * - after events were lost (a full queue, or the mode changed to events at gsi_open), a one-shot's voice reads 0, as
 *   its end may have been among them; a looped sample's reads 1 until gsn_stop;
 * - in the polled mode GS isn't told of an end: every voice reads 1 until gsn_stop, or until gsn_play gives the same
 *   voice to another sound. Don't wait on it there (gsn_events). */
unsigned gsn_playing(unsigned voice);

/* ---- music ------------------------------------------------------------------------------------------------------
 * The card's music in the formats OODOS's sound group plays: a MOD (an Amiga .mod file, whole), a .sid tune (the
 * file as it came, on the card's 6510 and SIDs), and a note block (the card's own). GS plays one piece at a time:
 * pause, resume, stop and gsn_music_state are the piece gsn_music_play last started. */
#define GSN_MOD   1u /* needs GSN_FT_MOD */
#define GSN_SID   2u /* needs GSN_FT_TUNES */
#define GSN_NOTES 3u

/* A piece of music of `kind`, `bytes` from memory, by DMA (SND_LOAD): *music its handle. Errors: gsn_sample_load's;
 * GS_E_BADARG for a file the card can't parse. */
unsigned gsn_music_load(unsigned kind, const void *data, uint32_t bytes, unsigned *music);

/* The same from an open file (SND_FLOAD), as gsn_sample_fload. */
unsigned gsn_music_fload(unsigned kind, unsigned file, uint32_t bytes, unsigned *music, uint32_t *loaded);

/* Play it, the piece played last stopped first, whatever its kind: a MOD from position `from`, going round from its
 * restart position with GSN_LOOP (else to the song's end); a tune's song `from` (0 its start song), until stopped; a
 * note block once (`from` 0). Errors: GS_E_STATE,
 * GS_E_BADARG (not music, flags), OODOS's (GS_E_BUSY: the SIDs a tune needs held by note music). */
unsigned gsn_music_play(unsigned music, unsigned flags, unsigned from);
#define GSN_LOOP 0x0001u

unsigned gsn_music_pause(void);  /* the piece held where it is, silent */
unsigned gsn_music_resume(void); /* on from there */
unsigned gsn_music_stop(void);   /* stopped; it stays loaded */

/* Music's level in the mix, 0-255: the tunes', the note blocks' and the MOD's sources together (gsn_mix). */
unsigned gsn_music_volume(unsigned level);

/* The piece's state, read from the card (its status command): GSN_STOPPED, GSN_PLAYING, GSN_PAUSED or GSN_ENDED.
 * GSN_STOPPED for none, or if the card is playing another piece of the same kind. */
unsigned gsn_music_state(void);
#define GSN_STOPPED 0u
#define GSN_PLAYING 1u
#define GSN_PAUSED  2u
#define GSN_ENDED   3u

/* ---- streams ----------------------------------------------------------------------------------------------------
 * A stream plays audio sent in chunks, for speech or anything too long to load whole: raw PCM or MP3, into a ring in
 * the card's store. The card asks for each chunk when its ring has room for one (its NEED event): gsn_stream_need
 * says so, and the program answers with gsn_stream_feed (or gsn_stream_ffeed, from a file). The card plays once its
 * prebuffer is in. Two streams may be open at once. */

/* A stream's format. Versioned by its length. */
struct gsn_stream {
    uint16_t len;        /* sizeof(struct gsn_stream) */
    uint8_t  codec;      /* GSN_PCM or GSN_MP3 */
    uint8_t  format;     /* GSN_STEREO, GSN_16BIT (PCM: 8-bit is unsigned, 16-bit signed, little-endian) */
    uint16_t rate;       /* frames a second */
    uint16_t prebuffer;  /* ms buffered before it plays (0: 500) */
    uint32_t ring;       /* the ring's bytes in the card's store, two chunks at least */
    uint32_t chunk;      /* the bytes the program sends a time (0: 32 KB), at most 16 MB */
};
#define GSN_PCM    0u
#define GSN_MP3    1u
#define GSN_STEREO 0x01u
#define GSN_16BIT  0x02u

/* Open a stream (the card's STREAM_OPEN): *stream its handle. Errors: GS_E_STATE, GS_E_BADARG, OODOS's
 * (GS_E_NOMEM the store full, GS_E_FULL 256 sounds; the card's refusal of a third stream). */
unsigned gsn_stream_open(const struct gsn_stream *fmt, unsigned *stream);

/* 1 if the card has asked for the stream's next chunk and none has been sent since (as of the last poll), with
 * *room (may be 0) the bytes its ring has free; else 0. */
unsigned gsn_stream_need(unsigned stream, uint32_t *room);

/* Send a chunk, `bytes` from memory, by DMA (SND_LOAD's STREAM_DATA). While gsn_stream_need is 1, at most its room:
 * more is GS_E_BADARG, before OODOS is asked. On success gsn_stream_need reads 0 until the card asks again; on a
 * failure it stays as it was, so the chunk can be sent again. */
unsigned gsn_stream_feed(unsigned stream, const void *data, uint32_t bytes);

/* Send a chunk from an open file, by DMA (SND_FLOAD): `bytes` from its position (0: the rest of the file, which must
 * fit the room); *loaded (may be 0) the bytes sent. A file's last chunk is what remains of it: send that (or 0),
 * then gsn_stream_end. The need and the room as gsn_stream_feed's; the file's position as gsn_sample_fload's (where
 * it was after a refusal; where the reads stopped after a failure part way). */
unsigned gsn_stream_ffeed(unsigned stream, unsigned file, uint32_t bytes, uint32_t *loaded);

unsigned gsn_stream_end(unsigned stream);    /* no more data: what is in plays out */
unsigned gsn_stream_pause(unsigned stream);
unsigned gsn_stream_resume(unsigned stream);
unsigned gsn_stream_close(unsigned stream);  /* stopped and freed */

/* The stream's state, read from the card (STREAM_STATUS): GSN_ST_ below, or GSN_ST_ERROR and up for a stream the
 * decoder gave up on. */
unsigned gsn_stream_state(unsigned stream);
#define GSN_ST_IDLE      0u
#define GSN_ST_BUFFERING 1u
#define GSN_ST_PLAYING   2u
#define GSN_ST_PAUSED    3u
#define GSN_ST_UNDERRUN  4u
#define GSN_ST_ENDED     5u
#define GSN_ST_ERROR     0x80u

/* ---- the card's events ------------------------------------------------------------------------------------------
 * A sound event as gsi_event gives it (kind GSI_EV_SOUND): OODOS's IEK_SOUND record, 16 bytes, the same size as
 * struct gsi_event, so a program casts. */
struct gsn_event {
    uint8_t  kind;     /* GSI_EV_SOUND */
    uint8_t  flags;    /* GSI_EF_LOST */
    uint8_t  event;    /* the card's kind: GSN_EV_ below; a program ignores one it doesn't know */
    uint8_t  status;   /* 0, or the card's error */
    uint32_t time;     /* when the card had it, by gsi_ms's clock */
    uint8_t  data[8];  /* its payload's first 8 bytes (the Programmer's Guide, chapter 9, "Events") */
};
#define GSN_EV_LOST         0x12u /* the card dropped events: +0-1 how many */
#define GSN_EV_TUNE_STARTED 0x20u
#define GSN_EV_TUNE_ENDED   0x23u
#define GSN_EV_VOICE_DONE   0x30u /* +0 the voice */
#define GSN_EV_VOICE_STOLEN 0x31u /* +0 the voice */
#define GSN_EV_MUSIC_DONE   0x42u
#define GSN_EV_NEED         0x50u /* +0-1 the stream, +2-5 its room */
#define GSN_EV_UNDERRUN     0x51u
#define GSN_EV_STREAM_ENDED 0x54u /* +0-1 the stream */
#define GSN_EV_MOD_POSITION 0x80u
#define GSN_EV_MOD_ENDED    0x81u

#endif
