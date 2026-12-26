; copy.s: OOGS's copy, under gst_upload and gst_download (gs/gst.h), in ca65 to OOCC's calling convention (oocc's
; spec/abi-65816.md: sections 3, 5 and 9).
;
; void gst_copy(uint32_t dst, uint32_t src, unsigned n): n bytes from the 24-bit address src to the 24-bit address
; dst, each a number. dst comes in A (low word) and X (bank), src at 4,s and 6,s, n at 8,s. Both addresses are
; reached through the direct page's scratch r0 and r1 by [dp],y, which adds Y to all 24 bits, so either may cross a
; bank. A word a step, then the last byte if n is odd. D, DBR and S kept; A, X and Y scratch; 16-bit registers back.
;
; Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).

        .setcpu "65816"
        .a16
        .i16

        .export _gst_copy

r0      = $00                   ; oocc816.inc's: scratch, 32 bits
r1      = $04

        .segment "LIBCODE2"

_gst_copy:
        sta     z:r0            ; dst
        stx     z:r0+2
        lda     4,s             ; src
        sta     z:r1
        lda     6,s
        sta     z:r1+2
        lda     8,s             ; n
        beq     done
        lsr     a               ; the words, and the odd byte in the carry
        php
        tax
        ldy     #0
        txa
        beq     odd
words:  lda     [r1],y
        sta     [r0],y
        iny
        iny
        dex
        bne     words
odd:    plp
        bcc     done
        sep     #$20
        .a8
        lda     [r1],y
        sta     [r0],y
        rep     #$20
        .a16
done:   rtl
