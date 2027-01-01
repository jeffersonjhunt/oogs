/* gsf_cases.h: the operands of gs_fixed's cases (oogs issue 37), shared by GSF.816 (progs/gsf.c, by oocc) and
 * test_fixed.cpp (by the host's C++), so both make the same pairs from the same seed: each entry k of the stream is
 * an edge pair while k < GSF_EDGES * GSF_EDGES (a = gsf_edges[k / GSF_EDGES], b = gsf_edges[k % GSF_EDGES]), and a
 * seeded pair after, gsf_pair's, in order, from one state. Unsigned arithmetic only, so the two compilers agree.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#ifndef GSF_CASES_H
#define GSF_CASES_H

#include <stdint.h>

/* The edges: 0, the ones, the 16-bit lines, the clamp's lines (|a| >> 14 against |b|: 16,384 as a quotient), the
 * halves, and the range's ends, each with its negation. */
static const uint32_t gsf_edges[] = {
    0x00000000ul, 0x00000001ul, 0xFFFFFFFFul, 0x00000002ul, 0xFFFFFFFEul, 0x00000003ul, 0xFFFFFFFDul,
    0x00003FFFul, 0x00004000ul, 0xFFFFC000ul, 0x00007FFFul, 0x00008000ul, 0xFFFF8000ul, 0x00008001ul,
    0x0000FFFFul, 0x00010000ul, 0xFFFF0000ul, 0x00010001ul, 0xFFFEFFFFul, 0x00018000ul, 0xFFFE8000ul,
    0x0001FFFFul, 0x00020000ul, 0xFFFE0000ul, 0x12345678ul, 0xEDCBA988ul, 0x3FFFFFFFul, 0x40000000ul,
    0xC0000000ul, 0x7FFF0000ul, 0x80010000ul, 0x7FFFFFFEul, 0x7FFFFFFFul, 0x80000001ul, 0x80000000ul,
};
#define GSF_EDGES ((unsigned)(sizeof gsf_edges / sizeof gsf_edges[0]))

/* The seeded pairs' generator: xorshift32, its state never 0. */
static uint32_t gsf_next(uint32_t *s)
{
    uint32_t x = *s;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}

/* A seeded operand: random bits shifted right by 0 to 31 (every size), negated half the time. */
static uint32_t gsf_value(uint32_t *s)
{
    const uint32_t r = gsf_next(s), c = gsf_next(s);
    const uint32_t m = r >> (unsigned)(c & 31u);

    return (c & 0x100u) ? 0u - m : m;
}

/* A seeded pair: a, and b a seeded operand, or (a quarter of them) the clamp's line, |a| >> 14 less 1, itself or
 * plus 1, either sign. */
static void gsf_pair(uint32_t *s, uint32_t *a, uint32_t *b)
{
    uint32_t c, m;

    *a = gsf_value(s);
    c = gsf_next(s);
    if ((c & 3u) == 0) {
        m = ((*a & 0x80000000ul) ? 0u - *a : *a) >> 14;
        m = m + (uint32_t)((c >> 2) % 3u) - 1u;
        *b = (c & 0x40u) ? 0u - m : m;
    } else {
        *b = gsf_value(s);
    }
}

#endif
