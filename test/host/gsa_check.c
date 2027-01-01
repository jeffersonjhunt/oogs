/* gsa_check.c: the host check of gsa_pack (src/gsa_rec.c, built here by the host's C compiler): every field of a job
 * a distinct value, the record's bytes compared with where the host contract puts each, by the contract's own names
 * (OOAP_J_* and OOAP_JO_*, oocc's vendored <ooap/ooap.h>, ooap's header), and the refusals of what a field can't hold.
 *
 *   test: gsa_pack_puts_every_field_where_the_host_contract_has_it
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include <stdio.h>
#include <string.h>

#include "gs.h"
#include "ooap.h"               /* (the contract's header: -iquote its folder) */

static unsigned failed, checks;

static void check(int ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failed;
        printf("gsa_check: FAILED %s\n", what);
    }
}

static unsigned u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned long u24(const uint8_t *p) { return p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16; }

/* An operand's 10 bytes against its fields: the handle, the first element, the stride and the pitch. */
static void operand(const uint8_t *o, unsigned h, unsigned long first, unsigned stride, unsigned long pitch,
                    const char *which)
{
    char w[64];

    snprintf(w, sizeof w, "%s's handle", which);
    check(u16(o + OOAP_JO_HANDLE) == h, w);
    snprintf(w, sizeof w, "%s's first element", which);
    check(u24(o + OOAP_JO_OFF) == first, w);
    snprintf(w, sizeof w, "%s's stride", which);
    check(u16(o + OOAP_JO_STRIDE) == stride, w);
    snprintf(w, sizeof w, "%s's pitch", which);
    check(u24(o + OOAP_JO_PITCH) == pitch, w);
}

int main(void)
{
    struct gsa_job j;
    struct gsa_rec r;
    unsigned i;

    check(GSA_RECLEN == OOAP_J_LEN && OOAP_JO_LEN == 10, "the record's length");

    /* Every field a value no other has, the signed ones negative. */
    memset(&j, 0, sizeof j);
    j.len = sizeof j;
    j.op = 0x81;
    j.flags = OOAP_JF_SAT | OOAP_JF_UNSIGNED;
    j.fmt = 4;
    j.scalar = 5;
    j.wa = OOAP_JW_4;
    j.wb = OOAP_JW_2;
    j.wd = OOAP_JW_1;
    j.ma = OOAP_JM_CIRCULAR;
    j.mb = OOAP_JM_BITREV;
    j.md = OOAP_JM_LINEAR;
    j.count = 0xBEEF;
    j.rows = 0x1234;
    j.param = 0xA55A;
    j.a.handle = 0x0102;
    j.a.first = 0xABCDEFul;
    j.a.stride = -2;
    j.a.pitch = -0x400000l;
    j.b.handle = 0x00FE;
    j.b.first = 0x000001ul;
    j.b.stride = 0x7FFF;
    j.b.pitch = 0x7FFFFFl;
    j.d.handle = 0xFFFF;
    j.d.first = 0xFFFFFFul;
    j.d.stride = -0x8000;
    j.d.pitch = -0x800000l;
    memset(&r, 0xCC, sizeof r);
    check(gsa_pack(&j, &r) == GS_OK, "gsa_pack");
    check(r.b[OOAP_J_OP] == 0x81, "OP");
    check(r.b[OOAP_J_FLAGS] == (OOAP_JF_SAT | OOAP_JF_UNSIGNED), "FLAGS");
    check(r.b[OOAP_J_WIDTHS] == (OOAP_JW_4 << OOAP_JW_A | OOAP_JW_2 << OOAP_JW_B | OOAP_JW_1 << OOAP_JW_D), "WIDTHS");
    check(r.b[OOAP_J_FMT] == 4, "FMT");
    check(u16(r.b + OOAP_J_COUNT) == 0xBEEF, "COUNT");
    check(u16(r.b + OOAP_J_ROWS) == 0x1234, "ROWS");
    check(r.b[OOAP_J_SCALAR] == 5, "SCALAR");
    check(r.b[OOAP_J_MODES] == (OOAP_JM_CIRCULAR << OOAP_JW_A | OOAP_JM_BITREV << OOAP_JW_B |
                                OOAP_JM_LINEAR << OOAP_JW_D), "MODES");
    check(u16(r.b + OOAP_J_PARAM) == 0xA55A, "PARAM");
    operand(r.b + OOAP_J_A, 0x0102, 0xABCDEFul, 0xFFFE, 0xC00000ul, "A");
    operand(r.b + OOAP_J_B, 0x00FE, 0x000001ul, 0x7FFF, 0x7FFFFFul, "B");
    operand(r.b + OOAP_J_D, 0xFFFF, 0xFFFFFFul, 0x8000, 0x800000ul, "D");
    check(r.b[42] == 0 && r.b[43] == 0, "+42-43 reserved, 0");

    /* A second job, every field 0: no byte of the first left behind. */
    memset(&j, 0, sizeof j);
    j.len = sizeof j;
    check(gsa_pack(&j, &r) == GS_OK, "gsa_pack of zeros");
    for (i = 0; i < GSA_RECLEN; ++i)
        check(r.b[i] == 0, "a job of zeros is 44 zeros");

    /* What a field can't hold. */
    check(gsa_pack(0, &r) == GS_E_BADARG, "j 0");
    check(gsa_pack(&j, 0) == GS_E_BADARG, "out 0");
    j.len = sizeof j - 1;
    check(gsa_pack(&j, &r) == GS_E_BADARG, "len wrong");
    j.len = sizeof j;
    j.wd = 4;
    check(gsa_pack(&j, &r) == GS_E_BADARG, "a width over 3");
    j.wd = 0;
    j.mb = 4;
    check(gsa_pack(&j, &r) == GS_E_BADARG, "a mode over 3");
    j.mb = 0;
    j.b.first = 0x1000000ul;
    check(gsa_pack(&j, &r) == GS_E_BADARG, "a first element past 24 bits");
    j.b.first = 0;
    j.d.pitch = 0x800000l;
    check(gsa_pack(&j, &r) == GS_E_BADARG, "a pitch past a signed 24 bits");
    j.d.pitch = -0x800001l;
    check(gsa_pack(&j, &r) == GS_E_BADARG, "a pitch below a signed 24 bits");

    printf("gsa_check: %u checks, %u failed\n", checks, failed);
    return failed != 0;
}
