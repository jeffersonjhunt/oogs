; gsr_col.s: OOGS's walk of a list of posts (gsr_cols, gs/gsr.h), and its maker of scalers, in ca65 to OOCC's calling
; convention (oocc's spec/abi-65816.md: sections 1, 3, 5 and 9, the LARGE model).
;
; unsigned gs__gsr_walk(struct gs__gsr_job *j): gsr.c's job (its J_ offsets below) in A (low word) and X (bank). For
; each post: its texture column checked (in the texture, and in one bank) and its 24-bit address put in r0; its columns
; clipped to the view's width (a post with none is passed over, its scaler not made); its height taken to an even one
; from 2 to hmax and its scaler looked up in the set's table (made by gs__gsr_make, in C, the first time: the program's
; data bank put back for the call); then the scaler called once for each column, with DBR the view's bank, X the
; column's offset in it, and A 8 bits. A scaler is called by pushing the return address and the scaler's entry (its
; address less one) and an RTL into it: its own RTL comes back.
;
; Returns 0, GS_E_BADARG (a post's texture column past the texture, or across a bank) or gs__gsr_make's error, with
; J_DONE the posts walked before it. D and DBR kept; r4-r7 (callee-saved) used and put back; A, X, Y and r0-r3 scratch;
; 16-bit registers back.
;
; Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).

        .setcpu "65816"
        .a16
        .i16

        .export _gs__gsr_walk
        .import _gs__gsr_make

r0      = $00                   ; oocc816.inc's: the texture column's address, for the scalers' LDA [r0],Y
r1      = $04                   ; (gs__gsr_emit: the maker's state)
r2      = $08                   ; the column after the post's last (X's end)
r3      = $0C                   ; the scaler's entry: its address less one (low word), its bank
r4      = $10                   ; (callee-saved) the post
r5      = $14                   ; the table, less 4
r6      = $18                   ; the job
r7      = $1C                   ; the posts left; at +2 the post's 2h, then its x

E_BADARG = 2

J_LIST   = 0                    ; struct gs__gsr_job, gsr.c's
J_N      = 4
J_WIDTH  = 6
J_BASE   = 8
J_BANK   = 10
J_TBL    = 12
J_HMAX   = 16
J_TEX    = 18
J_TEXLIM = 22
J_SET    = 26
J_DONE   = 30
J_BANKLIM = 32

P_X      = 0                    ; struct gsr_col, 10 bytes
P_W      = 2
P_H      = 4
P_TEX    = 6
P_SIZE   = 10

        .segment "LIBCODE"

_gs__gsr_walk:
        pei     (r4+2)        ; the callee-saved registers this uses
        pei     (r4)
        pei     (r5+2)
        pei     (r5)
        pei     (r6+2)
        pei     (r6)
        pei     (r7+2)
        pei     (r7)
        phb                     ; the program's data bank, at 1,s until the end
        sta     z:r6
        stx     z:r6+2
        ldy     #J_LIST
        lda     [r6],y
        sta     z:r4
        ldy     #J_LIST+2
        lda     [r6],y
        sta     z:r4+2
        ldy     #J_TBL
        lda     [r6],y
        sta     z:r5
        ldy     #J_TBL+2
        lda     [r6],y
        sta     z:r5+2
        ldy     #J_N
        lda     [r6],y
        sta     z:r7
        ldy     #J_BANK         ; DBR the view's bank: [dp],y, the stack and the direct page don't use it
        lda     [r6],y
        sep     #$20
        .a8
        pha
        plb
        rep     #$20
        .a16
        lda     z:r7
        bne     post
        jmp     ok

; ---- a post ------------------------------------------------------------------------------------------------------

badtex: lda     #E_BADARG
        brl     exit

post:   ldy     #P_TEX+2        ; the texture column: tex + texh within the texture (tex at most texlim)
        lda     [r4],y
        ldy     #J_TEXLIM+2
        cmp     [r6],y
        bcc     :+              ; (high word below: below)
        bne     badtex
        ldy     #P_TEX
        lda     [r4],y
        ldy     #J_TEXLIM
        cmp     [r6],y
        beq     :+
        bcs     badtex
:       ldy     #P_TEX          ; its address, 24 bits: r0 and its bank at r0+2
        lda     [r4],y
        ldy     #J_TEX
        clc
        adc     [r6],y
        sta     z:r0
        ldy     #P_TEX+2
        lda     [r4],y
        ldy     #J_TEX+2
        adc     [r6],y
        sta     z:r0+2
        lda     z:r0            ; the column in one bank: its start at most $10000 - texh in it
        ldy     #J_BANKLIM
        cmp     [r6],y
        beq     :+
        bcs     badtex
:

        ldy     #P_W            ; the columns: x to x + w, clipped to 0 and the width
        lda     [r4],y
        beq     next
        sta     z:r2
        ldy     #P_X
        lda     [r4],y
        bpl     xpos
        clc                     ; x below 0: x + w columns from 0, if any
        adc     z:r2
        bcc     next
        beq     next
        sta     z:r2
        lda     #0
xpos:   ldy     #J_WIDTH
        cmp     [r6],y
        bcs     next            ; at or past the width
        sta     z:r7+2
        eor     #$FFFF          ; width - x: the columns the view has from x
        sec
        adc     [r6],y
        cmp     z:r2
        bcs     :+
        sta     z:r2

:       ldy     #P_H            ; h: even, 2 to hmax
        lda     [r4],y
        and     #$FFFE
        bne     :+
        lda     #2
:       ldy     #J_HMAX
        cmp     [r6],y
        bcc     :+
        lda     [r6],y
:       asl     a               ; 2h: the entry's offset from the table less 4
        tay
        lda     [r5],y
        sta     z:r3
        iny
        iny
        lda     [r5],y
        and     #$00FF
        beq     miss            ; bank 0: not made yet
        sta     z:r3+2

draw:   lda     z:r7+2          ; X: the view's top left plus x; r2 the end
        clc
        ldy     #J_BASE
        adc     [r6],y
        tax
        clc
        adc     z:r2
        sta     z:r2
        sep     #$20
        .a8
col:    phk                     ; back to ret
        per     ret-1
        pei     (r3+1)          ; into the scaler: its bank and high byte, then its low byte
        lda     z:r3
        pha
        rtl
ret:    inx
        cpx     z:r2
        bne     col
        rep     #$20
        .a16

next:   lda     z:r4            ; the next post
        clc
        adc     #P_SIZE
        sta     z:r4
        bcc     :+
        inc     z:r4+2
:       dec     z:r7
        beq     ok
        jmp     post

ok:     lda     #0
        bra     exit

; ---- a height not made yet: gs__gsr_make(set, h), in C ----------------------------------------------------------

miss:   dey                     ; 2h again
        dey
        pei     (r0)            ; r0-r3 are scratch to C: the texture column and the columns kept
        pei     (r0+2)
        pei     (r2)
        phy
        phb                     ; the view's bank, for after
        sep     #$20
        .a8
        lda     10,s            ; the program's data bank, which C needs
        pha
        plb
        rep     #$20
        .a16
        tya                     ; h, on the stack
        lsr     a
        pha
        ldy     #J_SET+2        ; the set, in A and X
        lda     [r6],y
        tax
        ldy     #J_SET
        lda     [r6],y
        jsl     _gs__gsr_make
        ply
        plb
        ply                     ; 2h
        tax
        bne     fail            ; (A the error)
        pla
        sta     z:r2
        pla
        sta     z:r0+2
        pla
        sta     z:r0
        lda     [r5],y          ; the entry made
        sta     z:r3
        iny
        iny
        lda     [r5],y
        and     #$00FF
        sta     z:r3+2
        bra     draw
fail:   ply                     ; (the three words kept)
        ply
        ply
        bra     exit

; ---- the end: A the error -----------------------------------------------------------------------------------------

exit:   pha
        ldy     #J_N            ; the posts walked: n less those left
        lda     [r6],y
        sec
        sbc     z:r7
        ldy     #J_DONE
        sta     [r6],y
        ply                     ; the error
        plb
        pla
        sta     z:r7
        pla
        sta     z:r7+2
        pla
        sta     z:r6
        pla
        sta     z:r6+2
        pla
        sta     z:r5
        pla
        sta     z:r5+2
        pla
        sta     z:r4
        pla
        sta     z:r4+2
        tya
        rtl

; ---- the maker: gs__gsr_emit -----------------------------------------------------------------------------------------
;
; unsigned gs__gsr_emit(uint8_t *out, const struct gs__gsr_gen *g): the scaler gs__gsr_gen (gsr_ref.c) makes, the
; same bytes, from gs__gsr_start's state: out in A and X, g at 4,s. Returns its bytes. Each instruction is written by
; 16-bit stores at [r0],y, a store's second byte written over by the next instruction's first where it is past one.
; r4-r7 used and put back.

G_ROWS  = 0                     ; struct gs__gsr_gen, gsr_gen.h's
G_S     = 2
G_REM   = 4
G_Q     = 6
G_M     = 8
G_H     = 10
G_ROW   = 12
G_PITCH = 14

e_rows  = r2                    ; the rows left
e_s     = r2+2                  ; this row's texel
e_rem   = r3
e_row   = r3+2                  ; this row's operand
e_q     = r4
e_m     = r4+2
e_h     = r5
e_pitch = r5+2
e_last  = r6                    ; the texel loaded last ($8000 before the first: no texel's, nor one less)

        .export _gs__gsr_emit

_gs__gsr_emit:
        sta     z:r0
        stx     z:r0+2
        lda     4,s
        sta     z:r1
        lda     6,s
        sta     z:r1+2
        pei     (r4+2)
        pei     (r4)
        pei     (r5+2)
        pei     (r5)
        pei     (r6+2)
        pei     (r6)
        ldy     #G_ROWS
        lda     [r1],y
        sta     z:e_rows
        ldy     #G_S
        lda     [r1],y
        sta     z:e_s
        ldy     #G_REM
        lda     [r1],y
        sta     z:e_rem
        ldy     #G_Q
        lda     [r1],y
        sta     z:e_q
        ldy     #G_M
        lda     [r1],y
        sta     z:e_m
        ldy     #G_H
        lda     [r1],y
        sta     z:e_h
        ldy     #G_ROW
        lda     [r1],y
        sta     z:e_row
        ldy     #G_PITCH
        lda     [r1],y
        sta     z:e_pitch
        lda     #$8000
        sta     z:e_last
        ldy     #0
        lda     z:e_rows
        beq     e_end

e_row_: lda     z:e_s           ; a texel to load?
        cmp     z:e_last
        beq     e_sta
        lda     z:e_last
        inc     a
        cmp     z:e_s
        bne     e_ldy
        lda     #$00C8          ; INY (its second byte written over next)
        sta     [r0],y
        iny
        bra     e_lda
e_ldy:  lda     #$00A0          ; LDY #s
        sta     [r0],y
        iny
        lda     z:e_s
        sta     [r0],y
        iny
        iny
e_lda:  lda     #$00B7          ; LDA [r0],Y
        sta     [r0],y
        iny
        iny
        lda     z:e_s
        sta     z:e_last
e_sta:  lda     #$009D          ; STA row,X
        sta     [r0],y
        iny
        lda     z:e_row
        sta     [r0],y
        iny
        iny
        clc                     ; the next row: its operand, its texel
        adc     z:e_pitch
        sta     z:e_row
        lda     z:e_rem
        clc
        adc     z:e_m
        cmp     z:e_h
        bcc     :+
        sbc     z:e_h           ; (carry set)
        inc     z:e_s
:       sta     z:e_rem
        lda     z:e_s
        clc
        adc     z:e_q
        sta     z:e_s
        dec     z:e_rows
        bne     e_row_

e_end:  sep     #$20            ; RTL: one byte, so none past the scaler
        .a8
        lda     #$6B
        sta     [r0],y
        rep     #$20
        .a16
        iny
        pla
        sta     z:r6
        pla
        sta     z:r6+2
        pla
        sta     z:r5
        pla
        sta     z:r5+2
        pla
        sta     z:r4
        pla
        sta     z:r4+2
        tya
        rtl
