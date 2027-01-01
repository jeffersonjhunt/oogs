/* gsa_rec.c: gsa_pack, the card's JOB record from its fields (the host contract's, ooap-0.7's contracts/host.md,
 * "JOB ($20), LEN 44"). Plain C on what it is given, so the host check (test/host/gsa_check.c) builds this same file.
 *
 * Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).
 */
#include "gs.h"

/* The record's offsets (the host contract's OOAP_J_* and OOAP_JO_*, <ooap/ooap.h>). */
#define J_OP      0
#define J_FLAGS   1
#define J_WIDTHS  2
#define J_FMT     3
#define J_COUNT   4
#define J_ROWS    6
#define J_SCALAR  8
#define J_MODES   9
#define J_PARAM   10
#define J_A       12
#define J_B       22
#define J_D       32
#define JO_HANDLE 0
#define JO_OFF    2
#define JO_STRIDE 5
#define JO_PITCH  7

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put24(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
}

static int fits(const struct gsa_opnd *o)
{
    return o->first <= 0xFFFFFFul && o->pitch >= -0x800000l && o->pitch <= 0x7FFFFFl;
}

static void opnd(uint8_t *p, const struct gsa_opnd *o)
{
    put16(p + JO_HANDLE, o->handle);
    put24(p + JO_OFF, o->first);
    put16(p + JO_STRIDE, (unsigned)(uint16_t)o->stride);
    put24(p + JO_PITCH, (uint32_t)o->pitch);
}

unsigned gsa_pack(const struct gsa_job *j, struct gsa_rec *out)
{
    uint8_t *r;
    unsigned i;

    if (!j || !out || j->len != sizeof *j)
        return GS_E_BADARG;
    if ((j->wa | j->wb | j->wd | j->ma | j->mb | j->md) > 3u)
        return GS_E_BADARG;
    if (!fits(&j->a) || !fits(&j->b) || !fits(&j->d))
        return GS_E_BADARG;
    r = out->b;
    for (i = 0; i < GSA_RECLEN; ++i)
        r[i] = 0;
    r[J_OP] = j->op;
    r[J_FLAGS] = j->flags;
    r[J_WIDTHS] = (uint8_t)(j->wa | j->wb << 2 | j->wd << 4);
    r[J_FMT] = j->fmt;
    put16(r + J_COUNT, j->count);
    put16(r + J_ROWS, j->rows);
    r[J_SCALAR] = j->scalar;
    r[J_MODES] = (uint8_t)(j->ma | j->mb << 2 | j->md << 4);
    put16(r + J_PARAM, j->param);
    opnd(r + J_A, &j->a);
    opnd(r + J_B, &j->b);
    opnd(r + J_D, &j->d);
    return GS_OK;
}
