/* gs/gsf.h: OOGS's fixed point, prefix gsf_: 16.16 numbers multiplied and divided. Included by gs.h, and complete
 * alone: gsf_ needs no gs_init and none of GS's state, so a program may include <gs/gsf.h> alone and link only it.
 *
 * A gsf_t is a number times 65,536 in a signed 32-bit word: its high 16 bits the whole part, its low 16 the
 * fraction. Adding, subtracting and comparing them are C's own; multiplying and dividing need the 64-bit product or
 * dividend in between, which is what these two calls are for.
 *
 *     gsf_t speed = GSF_ONE * 3 / 2;             (1.5)
 *     x += gsf_mul(speed, cosine[angle]);
 *     scale = gsf_div(GSF_ONE * 160, distance);   (a fixed clamp, never a fault, for a distance near 0)
 *
 * **Their answers are those of id Software's FixedMul and FixedDiv** (DOOM's source, m_fixed.c), bit for bit, so a
 * game ported from it, or written the same way, gets the same numbers:
 *
 * - gsf_mul(a, b): the 64-bit product a * b shifted right 16 places, and its low 32 bits kept. The shift rounds
 *   toward minus infinity (the floor), not toward 0: gsf_mul(-1, 1), -1/65536 times 1/65536, is -1, the lowest
 *   negative step, not 0. A product past the range wraps, as id's does.
 * - gsf_div(a, b): a * 65536 / b, toward 0, where it is in range; and id's clamp first: when |a| >> 14 >= |b| (the
 *   quotient 16,384 or more, or b 0), GSF_MIN if a and b have opposite signs (the sign bit of a ^ b), else GSF_MAX.
 *   |GSF_MIN| is taken as id's C takes it, as itself: b = GSF_MIN always clamps, and a = GSF_MIN never does. Where
 *   id's FixedDiv then has no answer (a = GSF_MIN with |b| below 65,536, b 0 among them, or b -65,536: the quotient
 *   outside 32 bits; DOOM stops there with "FixedDiv: divide by zero"), gsf_div gives the clamp's. (With b 65,536
 *   the quotient is GSF_MIN, the clamp's answer too.)
 *
 * **Two builds, one answer.** `oogs.lib` multiplies and divides by oocc's runtime helpers, on any OO-2.
 * `oogs-muldiv.lib` is the library built with `cl65 -muldiv`: these two run on the NorthBridge's multiply and divide
 * unit (chipset revision 7, kit oo2/0.17), with interrupts off from the first operand to the result (so both CPUs,
 * and every thread, may call them at once), and the rest of GS's multiplies too. A program built with `-muldiv` links
 * `oogs-muldiv.lib`, which stops it at its start on an older chipset (oocc's check: "this program needs the
 * NorthBridge multiplier"), and which links with nothing else: without `-muldiv` it fails to link (__oocc_muldiv). A
 * program built without it links `oogs.lib`, which never touches the unit.
 *
 * Both are job-safe (docs/reference.md): they keep nothing between calls. From assembly: a in A (low word) and X
 * (high word), b at 4,s and 6,s, the answer in A and X; Y and the direct page's scratch r0 to r3 are changed.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GS_GSF_H
#define GS_GSF_H

#include <stdint.h>

/* A 16.16 number: the value times 65,536. */
typedef int32_t gsf_t;

#define GSF_ONE  ((gsf_t)0x00010000L)              /* 1.0 */
#define GSF_MAX  ((gsf_t)0x7FFFFFFFL)              /* the largest, 32,767 and 65,535/65,536; gsf_div's clamp */
#define GSF_MIN  ((gsf_t)(-0x7FFFFFFFL - 1))       /* the smallest, -32,768; gsf_div's clamp */

/* a * b: id's FixedMul, ((int64) a * b) >> 16, its low 32 bits. */
gsf_t gsf_mul(gsf_t a, gsf_t b);

/* a / b: id's FixedDiv, (a << 16) / b toward 0, with its clamp to GSF_MIN or GSF_MAX (above). */
gsf_t gsf_div(gsf_t a, gsf_t b);

#endif
