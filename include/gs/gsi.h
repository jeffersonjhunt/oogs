/* gs/gsi.h: OOGS's input and timing, prefix gsi_. Included by gs.h.
 *
 * Input by the model decided for GS (the owner, 2026-12-21): **state in an area the program reads with plain loads**
 * (the keys held, the mouse), as OOLIB's event area was, **and calls for events**. GS keeps the area itself: each
 * gsi_poll reads the events OODOS's input queue holds (IN_READ), brings the area up to date by them, and keeps them
 * for gsi_event, so a frame costs one poll and the reads cost nothing. OODOS 2 keeps no such area for a program; GS's
 * is up to date as of the last poll.
 *
 * Timing: OODOS's millisecond clock, GS's frame counter (the flips), and pacing, which gsd_flip keeps.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSI_H
#define GS_GSI_H

#include <stdint.h>

/* An event: OODOS's input event, 16 bytes, as IN_READ gives it (the OODOS 2.x Programmer's Guide, chapter 3,
 * IN_READ), so a program moving from OOUI's events finds the same record. */
struct gsi_event {
    uint8_t  kind;     /* GSI_EV_ below; a program ignores a kind it doesn't know */
    uint8_t  flags;    /* GSI_EF_ below */
    uint8_t  unit;     /* a gamepad's number; else 0 */
    uint8_t  mods;     /* the modifiers after it: bit 0 left Ctrl, 1 left Shift, 2 left Alt, 3 left GUI, 4-7 right */
    uint32_t time;     /* when, by gsi_ms's clock */
    uint16_t code;     /* a key: its USB HID usage; the mouse: its buttons */
    int16_t  x;        /* the mouse: its movement */
    int16_t  y;
    int8_t   z;        /* the mouse: the wheel's movement */
    uint8_t  ch;       /* a key: the character it made, with GSI_EF_CHAR */
};

#define GSI_EV_KEY     1u
#define GSI_EV_MOUSE   2u
#define GSI_EV_GAME    3u
#define GSI_EV_DEVICE  4u
#define GSI_EV_PAD     5u
#define GSI_EV_SOUND   6u    /* the sound card's, while GS holds it (gs/gsn.h's struct gsn_event) */
#define GSI_EF_UP      0x01u /* a key let go (else pressed) */
#define GSI_EF_REPEAT  0x02u /* the keyboard's repeat of a key held */
#define GSI_EF_CHAR    0x04u /* ch holds a character */
#define GSI_EF_LOST    0x80u /* events were lost before this one */

/* The state area. Versioned by its length, as every GS record. */
struct gsi_state {
    uint16_t len;      /* this record's bytes, as GS fills it */
    uint16_t flags;    /* GSI_SF_ below */
    uint8_t  keys[32]; /* the keys held, by USB HID usage u: bit (u & 7) of keys[u >> 3] */
    uint8_t  mods;     /* the modifiers held */
    uint8_t  buttons;  /* the mouse's buttons held: bit 0 left, 1 right, 2 middle */
    int16_t  mx;       /* the mouse's place on the screen, in its pixels, kept within it (gsi_mouse_area) */
    int16_t  my;
    int16_t  dx;       /* its movement since the poll before */
    int16_t  dy;
    int8_t   wheel;    /* the wheel's movement since the poll before */
    uint8_t  devices;  /* bit 0 a keyboard, 1 a mouse, 2 a gamepad, as the USB card has them: the keyboard gone,
                        * its keys and mods read 0; the mouse gone, its buttons */
    uint32_t ms;       /* gsi_ms's clock at the poll */
    uint32_t frame;    /* gsi_frame's count at the poll */
};

#define GSI_SF_OPEN    0x0001u /* GS has the input device */
#define GSI_SF_LOST    0x0002u /* this poll found events lost: the keys held were cleared, the modifiers and
                                * buttons read afresh. A key still held reads as up until pressed again (the card
                                * repeats only the last key pressed: that one may come back with its repeat) */

#define GSI_HELD(st, u) (((st)->keys[(u) >> 3] >> ((u) & 7)) & 1)

/* gsi_open's kinds */
#define GSI_KEYS   0x0001u /* key presses and releases */
#define GSI_MOUSE  0x0002u /* the mouse */
#define GSI_SHARE  0x8000u /* the console keeps the characters typed too (else they are the program's alone) */

/* Own the input device (OODOS's IN_OPEN): `kinds` GSI_KEYS and GSI_MOUSE, the characters typed kept from the
 * console unless GSI_SHARE. gsi_poll opens it with GSI_KEYS | GSI_MOUSE if the program hasn't. Errors: OODOS's
 * (GS_E_NODEV no USB card, GS_E_BUSY another program has it). */
unsigned gsi_open(unsigned kinds);

/* Give it back. gs_shutdown does, and OODOS at the program's end. */
unsigned gsi_close(void);

/* Bring the state area up to date: every event waiting is read and kept for gsi_event (64 at most kept; past that
 * the oldest kept go, and the next gsi_event carries GSI_EF_LOST). `in` (may be 0) gets a copy of the area, its
 * in->len set first to the room. */
unsigned gsi_poll(struct gsi_state *in);

/* GS's state area itself, for plain loads: as of the last gsi_poll. */
const struct gsi_state *gsi_state(void);

/* The next event kept by gsi_poll, the oldest first: 1 and *e filled, or 0 when none is kept. */
unsigned gsi_event(struct gsi_event *e);

/* Wait until an event comes or `ms` milliseconds pass, asleep (OODOS's IN_WAIT; before input interface 4, by the
 * clock), then poll: what came is in the area and kept for gsi_event. */
unsigned gsi_wait(unsigned ms);

/* The mouse kept within 0 to width - 1 and 0 to height - 1: the screen's size at gsd_mode, or this. */
unsigned gsi_mouse_area(unsigned width, unsigned height);
/* The mouse put at (x, y). */
unsigned gsi_mouse_at(int x, int y);

/* The milliseconds since the machine started (OODOS's TM_MS: the clock every event's time is on). */
uint32_t gsi_ms(void);

/* Frames shown: gsd_flip's count since gs_init. (Vertical blanks GS didn't wait for aren't counted: that needs
 * OODOS's vertical blank events, O3.) */
uint32_t gsi_frame(void);

/* Pace the frames (GS_E_INIT before gs_init): gsd_flip shows at most `hz` frames a second, waiting (asleep, then for the blank) until the next
 * frame's time by gsi_ms, so a game's frame keeps the rate it was made for (Wolfenstein 3D's 70, DOOM's 35) on a
 * faster screen. 0, the default, paces by gsd_interval alone. A frame later than its time isn't caught up: the next
 * is due a whole frame after it. */
unsigned gsi_pace(unsigned hz);

/* Sleep `ms` milliseconds (OODOS's TM_SLEEP): the CPU given to others. */
unsigned gsi_sleep(unsigned ms);

#endif
