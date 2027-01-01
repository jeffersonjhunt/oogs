/* gsf.c: OOGS's fixed point (gs/gsf.h) in oogs.lib, by oocc's runtime helpers: no multiply or divide on the
 * NorthBridge's unit. oogs-muldiv.lib takes gsf_md.s in its place (the Makefile).
 *
 * gsf_mul: the middle 32 bits of the unsigned 64-bit product of a's and b's bits (bits 16 to 47), from their 16-bit
 * halves: three products of 16 by 16 bits (oocc's n816_mul32 takes those by its 16-bit path) and one of which only
 * the low 16 bits count. The signed product is the unsigned one less b * 2^32 when a is negative and a * 2^32 when b
 * is: after the shift of 16, b's and a's low words off the answer's high word. Nothing else of the signs is needed,
 * and the floor comes with it.
 *
 * gsf_div: the clamp as gs/gsf.h says, on the magnitudes; then the quotient of |a| * 2^16 by |b|, which is then below
 * 2^31. A divisor below 2^16 takes oocc's 32-bit divide and remainder, each by its 16-bit path: the whole part
 * |a| / |b| and its remainder, then the remainder * 2^16 / |b|, the fraction's 16 bits; a larger one, the 64-bit
 * divide (n816_udiv64). Measured on the emulated OO-2 (the
 * seeded pairs of test/oo2/progs/gsf_cases.h), that is faster than the 64-bit divide alone, or than either with 16
 * or 32 passes of shift and subtract in C: reported in the pull request, not pinned.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <gs/gsf.h>

#ifdef __OOCC_MULDIV__
#error "gsf.c is oogs.lib's: oogs-muldiv.lib takes gsf_md.s"
#endif

gsf_t gsf_mul(gsf_t a, gsf_t b)
{
    const uint32_t ua = (uint32_t)a, ub = (uint32_t)b;
    const uint16_t al = (uint16_t)ua, ah = (uint16_t)(ua >> 16), bl = (uint16_t)ub, bh = (uint16_t)(ub >> 16);
    uint32_t m;

    m = (((uint32_t)al * bl) >> 16) + (uint32_t)al * bh + (uint32_t)ah * bl +
        ((uint32_t)(uint16_t)((unsigned)ah * bh) << 16);
    if (a < 0)
        m -= ub << 16;
    if (b < 0)
        m -= ua << 16;
    return (gsf_t)m;
}

gsf_t gsf_div(gsf_t a, gsf_t b)
{
    const uint32_t ua = a < 0 ? 0u - (uint32_t)a : (uint32_t)a;
    const uint32_t ub = b < 0 ? 0u - (uint32_t)b : (uint32_t)b;
    uint32_t q;

    if (ub == 0x80000000ul)                 /* b = GSF_MIN: id's |b| is negative, below every |a| >> 14 */
        goto clamp;
    if (ua == 0x80000000ul) {               /* a = GSF_MIN: id's |a| >> 14 is negative, and never clamps... */
        if (ub <= 0x10000ul)                /* ...but here the quotient is outside 32 bits (b 0 among them), or is
                                             * GSF_MIN (b 65,536), the clamp's answer */
            goto clamp;
    } else if ((ua >> 14) >= ub) {
        goto clamp;
    }
    if (ub <= 0xFFFFul) {
        q = ua / ub;
        q = q << 16 | ((ua % ub) << 16) / ub;
    } else {
        q = (uint32_t)(((unsigned long long)ua << 16) / ub);
    }
    return (a ^ b) < 0 ? (gsf_t)(0u - q) : (gsf_t)q;
clamp:
    return (a ^ b) < 0 ? GSF_MIN : GSF_MAX;
}
