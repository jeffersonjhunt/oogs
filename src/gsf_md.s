; gsf_md.s: OOGS's fixed point (gs/gsf.h) in oogs-muldiv.lib, on the NorthBridge's multiply and divide unit (chipset
; revision 7: oo-2's hw/design.md, "Revision 7: the multiplier and divider"; oocc's -muldiv), in ca65 to OOCC's calling
; convention (oocc's spec/abi-65816.md: sections 3 and 5). oogs.lib takes gsf.c in its place (the Makefile).
;
; gsf_t gsf_mul(gsf_t a, gsf_t b), gsf_t gsf_div(gsf_t a, gsf_t b): a in A (low word) and X (high word), b at 4,s and
; 6,s; the answer in A and X. The unit is unsigned and has one copy for each CPU at the same address: each use runs
; with interrupts off on its CPU from its first store to its last load (PHP, SEI ... PLP), so nothing between can
; change the unit's registers, and nothing saves them. A result read before it is ready holds the CPU (RDY) until it
; is. D, DBR and S kept; A, X, Y and the scratch r0 to r3 changed; 16-bit registers back.
;
; The module forces in __oocc_muldiv, oocc's lib/muldiv.lib's: a program links this only with -muldiv, and so has
; oocc's check at its start, which stops it on a chipset without the unit.
;
; Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).

        .setcpu "65816"
        .a16
        .i16
        .macpack longbranch

        .export _gsf_mul, _gsf_div
        .forceimport __oocc_muldiv

r0      = $00                   ; oocc816.inc's: scratch, 32 bits each
r1      = $04
r2      = $08
r3      = $0C

NB_MDA  = $F8D100               ; operand A: a multiply's low N bits, a divide's dividend its low 2N
NB_MDB  = $F8D110               ; operand B, its low N bits: writing its high byte at the width starts the operation
NB_MDP  = $F8D120               ; the product, 2N bits; a divide's quotient, N bits
NB_MDCTL = $F8D130              ; bits 1-0 the width (1: N = 32), bit 7 a divide
MD_MUL32 = $0001
MD_DIV32 = $0081

        .segment "LIBCODE2"

; a * b: the unsigned product of a's and b's bits, 64 bits, whose bits 16 to 47 are the answer before the signs. The
; signed product is it less b * 2^32 when a is negative and a * 2^32 when b is, which after the shift of 16 takes b's
; and a's low words off the answer's high word; the floor comes with it (gsf.c's way, the unit's product in place of
; the helpers').
_gsf_mul:
        sta     z:r0            ; a
        stx     z:r0+2
        php
        sei
        sta     f:NB_MDA
        txa
        sta     f:NB_MDA+2
        lda     #MD_MUL32
        sta     f:NB_MDCTL
        lda     5,s             ; b (4,s before the PHP)
        sta     f:NB_MDB
        lda     7,s
        sta     f:NB_MDB+2      ; B's high byte, last: the multiply starts
        lda     f:NB_MDP+2      ; the product's bits 16-31: the answer's low word
        sta     z:r1
        lda     f:NB_MDP+4      ; bits 32-47: its high word, before the signs
        plp
        ldy     z:r0+2
        bpl     @apos
        sec                     ; a < 0: less b << 16
        sbc     4,s
@apos:  tax
        lda     6,s
        bpl     @bpos
        txa
        sec                     ; b < 0: less a << 16
        sbc     z:r0
        tax
@bpos:  lda     z:r1
        rtl

; a / b: gsf.c's clamp on the magnitudes, |a| in r0 and |b| in r1; then |a| * 2^16 divided by |b| on the unit at 32
; bits (a dividend of 64), whose quotient is below 2^31 there; its sign then a ^ b's, kept in r3's bit 15.
_gsf_div:
        sta     z:r0
        stx     z:r0+2
        txa
        eor     6,s             ; a's and b's high words: the answer's sign in bit 15
        sta     z:r3
        cpx     #$8000
        bcc     @apos
        lda     #$0000          ; |a|
        sec
        sbc     z:r0
        sta     z:r0
        lda     #$0000
        sbc     z:r0+2
        sta     z:r0+2
@apos:  lda     4,s
        sta     z:r1
        lda     6,s
        sta     z:r1+2
        bpl     @bpos
        lda     #$0000          ; |b|
        sec
        sbc     z:r1
        sta     z:r1
        lda     #$0000
        sbc     z:r1+2
        sta     z:r1+2
@bpos:  cmp     #$8000          ; (A: |b|'s high word) b = GSF_MIN: id's |b| is negative, below every |a| >> 14
        jeq     @clamp
        lda     z:r0+2
        cmp     #$8000
        bne     @id
        lda     z:r1+2          ; a = GSF_MIN: id's |a| >> 14 is negative and never clamps, but with |b| 65,536 or
        beq     @clamp          ; less (b 0 too) the quotient is outside 32 bits, or GSF_MIN: the clamp's answer
        cmp     #$0001
        bne     @divide
        lda     z:r1
        beq     @clamp
        bra     @divide
@id:    lda     z:r0            ; |a| >> 14 into r2: A its bits 14-29, r2+2 its bits 30-31
        asl     a
        sta     z:r2
        stz     z:r2+2
        lda     z:r0+2
        rol     a
        rol     z:r2+2
        asl     z:r2
        rol     a
        rol     z:r2+2
        sta     z:r2
        lda     z:r2+2          ; |a| >> 14 >= |b|: the clamp
        cmp     z:r1+2
        bne     @high
        lda     z:r2
        cmp     z:r1
@high:  bcs     @clamp
@divide:
        php
        sei
        lda     #MD_DIV32
        sta     f:NB_MDCTL
        lda     #$0000          ; A = |a| << 16, 64 bits
        sta     f:NB_MDA
        sta     f:NB_MDA+6
        lda     z:r0
        sta     f:NB_MDA+2
        lda     z:r0+2
        sta     f:NB_MDA+4
        lda     z:r1            ; B = |b|
        sta     f:NB_MDB
        lda     z:r1+2
        sta     f:NB_MDB+2      ; B's high byte, last: the divide starts
        lda     f:NB_MDP+2      ; the quotient
        tax
        lda     f:NB_MDP
        plp
        bit     z:r3
        bpl     @done
        eor     #$FFFF          ; negative: its negation
        clc
        adc     #$0001
        sta     z:r2
        txa
        eor     #$FFFF
        adc     #$0000
        tax
        lda     z:r2
@done:  rtl
@clamp: bit     z:r3
        bmi     @min
        lda     #$FFFF          ; GSF_MAX
        ldx     #$7FFF
        rtl
@min:   lda     #$0000          ; GSF_MIN
        ldx     #$8000
        rtl
