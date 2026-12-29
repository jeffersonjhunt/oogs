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
; A scaler's entry is read bank first, and its low word only once the bank isn't 0 (oogs issue 23): gs__gsr_make writes
; the bank last, under its lock, so a part on the other CPU (gsr_cols_at, from a job) never enters a half-made entry.
; A miss calls the maker, which looks at the entry again under the lock: two parts that miss together make it once.
;
; The job's texture fields are read once a call into the walk's own words on the stack (oogs issue 19): the texture's
; address, the address of the last texture column allowed (the address plus texlim), and banklim. Each post's tex is
; read once: its address is tex plus the texture's, and tex is at most texlim when that address is at most the last
; one's (no carry past 32 bits, so the order is kept).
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

W_TEXLO  = 1                    ; the walk's own words on the stack, from S + 1: the texture's address,
W_TEXHI  = 3
W_ALIMLO = 5                    ;   the last texture column's (the texture's address plus texlim)
W_ALIMHI = 7
W_BLIM   = 9                    ;   and banklim
W_FRAME  = 10

        .segment "LIBCODE2"

_gs__gsr_walk:
        pei     (r4+2)        ; the callee-saved registers this uses
        pei     (r4)
        pei     (r5+2)
        pei     (r5)
        pei     (r6+2)
        pei     (r6)
        pei     (r7+2)
        pei     (r7)
        phb                     ; the program's data bank, at W_FRAME+1,s until the end
        sta     z:r6
        stx     z:r6+2
        tsc                     ; the walk's words
        sec
        sbc     #W_FRAME
        tcs
        ldy     #J_TEX          ; (the texture's address is 24 bits and texlim within it: no carry out)
        lda     [r6],y
        sta     W_TEXLO,s
        ldy     #J_TEXLIM
        clc
        adc     [r6],y
        sta     W_ALIMLO,s
        ldy     #J_TEX+2
        lda     [r6],y
        sta     W_TEXHI,s
        ldy     #J_TEXLIM+2
        adc     [r6],y
        sta     W_ALIMHI,s
        ldy     #J_BANKLIM
        lda     [r6],y
        sta     W_BLIM,s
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

post:   ldy     #P_TEX          ; the texture column's address, tex plus the texture's: r0 and its bank at r0+2
        lda     [r4],y
        clc
        adc     W_TEXLO,s
        sta     z:r0
        tax                     ; (its low word, for the checks)
        ldy     #P_TEX+2
        lda     [r4],y
        adc     W_TEXHI,s
        bcs     badtex          ; past 32 bits: tex past the texture
        sta     z:r0+2
        cmp     W_ALIMHI,s      ; tex + texh within the texture: the address at most the last column's
        bcc     inbank          ; (high word below: below)
        bne     badtex
        txa
        cmp     W_ALIMLO,s
        beq     inbank
        bcs     badtex
inbank: txa                     ; the column in one bank: its start at most $10000 - texh in it
        cmp     W_BLIM,s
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
        iny                     ; its bank first (oogs issue 23): the maker writes it last, so once it isn't 0 the
        iny                     ; entry is whole, though another CPU's part made it
        lda     [r5],y
        and     #$00FF
.ifdef GSR_HOLD
        jsr     hold            ; (the tests' build: test 19's hold, between the two reads)
.endif
        beq     miss            ; bank 0: not made yet
        sta     z:r3+2
        dey                     ; then its low word
        dey
        lda     [r5],y
        sta     z:r3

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
        lda     W_FRAME+10,s    ; the program's data bank, which C needs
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
        tsc                     ; the walk's words given back
        clc
        adc     #W_FRAME
        tcs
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

; ---- the tests' hold (GSR_HOLD: test/oo2/tests.cmake's GSJH.816 alone, never oogs.lib) -----------------------------
;
; Test 19 of the oocs wiki's "OODOS threads and OOGS jobs" holds a part between the walk's two reads of a scaler
; entry, its bank read and its low word not yet. The program's gs__hold: a word, the height to hold at (0: none);
; a byte the first walker to reach it there with that height claims (the locked TSB of $80), then spins until the
; byte after is not 0, which the test writes through the emulator's memory. A, Y, the flags and DBR kept: Y is 2h + 2.

.ifdef GSR_HOLD
        .import _gs__hold
hold:   php
        pha
        phy
        phb
        sep     #$20
        .a8
        lda     #^_gs__hold
        pha
        plb
        rep     #$20
        .a16
        tya                     ; 2h + 2: h + 1, less 1
        lsr     a
        dec     a
        cmp     a:_gs__hold
        bne     @no
        sep     #$20
        .a8
        lda     #$80
        tsb     a:_gs__hold+2
        bne     @no8            ; another walker holds, or held
@spin:  lda     a:_gs__hold+3
        beq     @spin
@no8:   rep     #$20
        .a16
@no:    plb
        ply
        pla
        plp
        rts
.endif

; ---- the run walk: gs__gsr_rwalk -------------------------------------------------------------------------------------
;
; unsigned gs__gsr_rwalk(struct gs__gsr_job *j): gsr_runs's walk, the job in A and X as the post walk's. The job's
; fields it reads are copied to its own words on the stack at the start. For each run: t0 and t1 checked (t0 = t1:
; nothing drawn); then, unless its x, w, h, tex and top are the last run's (the same post again: what follows is kept
; from that run), its texture column checked and put in r0, as a post's; its columns clipped to the view's width; its
; height taken to an even one; the scaler and the run table for that height looked up (each made in C the first time;
; what the walk reads of them kept while the height repeats); its top row (the run's own, or the set's for
; GSR_TOP_SET). Its rows, texel t0's first to texel t1's first (the run table's rf[]), clipped to the view's rows y0 to
; y1 (each taken to the view). Then those of them among the scaler's own rows (R0 to R1) go the fast way, and any
; others, above them or below, the plain way:
;
;   the fast way: DBR and X put where the scaler's stores, made for the set's placement, land on the run's rows (the
;   view's top left, plus x, plus (top - the set's top) * pitch: a 24-bit sum, the 65816's indexed store carrying into
;   the next bank; kept while the height and top repeat, and no sum at all for the set's own top); the byte at the
;   start of the row after the last made an RTL (unless that row is R1, where the scaler's own RTL is); and for each
;   column Y and A loaded with the first row's texel and the scaler entered at that row's store. The byte put back.
;
;   the plain way (rows the scaler hasn't: a post taller than the set's view, placed off its centring): DBR the view's
;   bank and X a column's address in it, each row's texel from the run table's tex[] and stored at X, X stepped by the
;   pitch.
;
; Returns as the post walk does, J_DONE the runs walked before an error. r4-r7 used and put back.

        .export _gs__gsr_rwalk
        .import _gs__gsr_rmake

J_RTBL   = 34
J_VROW   = 38
J_VH     = 42
J_TEXH   = 44
J_PITCH  = 46
J_PDBR   = 48

R_X      = 0                    ; struct gsr_run, 20 bytes
R_W      = 2
R_H      = 4
R_TEX    = 6
R_T0     = 10
R_T1     = 12
R_TOP    = 14
R_Y0     = 16
R_Y1     = 18
R_SIZE   = 20

RT_R0    = 0                    ; a run table, gsr_gen.h's
RT_R1    = 2
RT_TOP   = 4
RT_OTEX  = 6
RT_OOFF  = 8
RT_RF    = 10

L_A      = 1                    ; the walk's own words on the stack, from S + 1: the run's rows, its first and the one
L_B      = 3                    ;   after its last (the post's rows); the fast way's, once it is split
L_TOP    = 5                    ; its top row in the view
L_W      = 7                    ; its columns
L_BLO    = 9                    ; the fast way's X (or the plain way's first address), low word
L_BHI    = 11                   ;   and its bank
L_PAT    = 13                   ; the patched byte's address (in the scaler's bank)
L_SAV    = 15                   ; the byte it was
L_PITCH  = 17
L_H2     = 19                   ; 2h
L_X      = 21                   ; its first column, clipped
L_PA     = 23                   ; rows for the plain way: the first and how many (0: none)
L_PN     = 25
L_QA     = 27                   ;   and a second part, below the scaler's (0: none)
L_QN     = 29
L_LO     = 31                   ; y0 and y1, taken to the view
L_HI     = 33
L_TEXLO  = 35                   ; the job's, copied at the start
L_TEXHI  = 37
L_TLIMLO = 39
L_TLIMHI = 41
L_BLIM   = 43
L_TEXH   = 45
L_WIDTH  = 47
L_HMAX   = 49
L_VH     = 51
L_BASE   = 53
L_BANK   = 55
L_VRLO   = 57
L_VRHI   = 59
L_RTLO   = 61
L_RTHI   = 63
C_H2     = 65                   ; the height looked up last (2h, 0 none): r1 its run table, and of it
C_SLO    = 67                   ;   its scaler: the entry (its address less one) and bank
C_SBK    = 69
C_R0     = 71                   ;   the run table's R0, R1 and the set's top
C_R1     = 73
C_STOP   = 75
C_OTEX   = 77                   ;   tex[]'s offset in it, and off[]'s less 2 R0
C_OFFB   = 79
D_H2     = 81                   ; the last X base made by a sum (2h and top, D_H2 0 none), and its low word and bank
D_TOP    = 83
D_XLO    = 85
D_XBK    = 87
K_OK     = 89                   ; the last run's post, if K_OK: x, w, h, tex and top as the run had them
K_X      = 91
K_W      = 93
K_H      = 95
K_TLO    = 97
K_THI    = 99
K_TOP    = 101
FRAME    = 102

; Call a maker in C, fn(set, h), with r0-r3 kept and the program's data bank: Y 2h in and out, A the error (Z if 0).
.macro  MAKE fn
        pei     (r0)
        pei     (r0+2)
        pei     (r1)
        pei     (r1+2)
        pei     (r2)
        pei     (r2+2)
        pei     (r3)
        pei     (r3+2)
        phy
        phb
        ldy     #J_PDBR
        lda     [r6],y
        sep     #$20
        .a8
        pha
        plb
        rep     #$20
        .a16
        lda     2,s             ; 2h
        lsr     a
        pha                     ; h, on the stack
        ldy     #J_SET+2
        lda     [r6],y
        tax
        ldy     #J_SET
        lda     [r6],y
        jsl     fn
        tax                     ; the error
        pla
        plb
        ply
        pla
        sta     z:r3+2
        pla
        sta     z:r3
        pla
        sta     z:r2+2
        pla
        sta     z:r2
        pla
        sta     z:r1+2
        pla
        sta     z:r1
        pla
        sta     z:r0+2
        pla
        sta     z:r0
        txa
.endmacro

; A job's word to the walk's own.
.macro  COPY jf, lf
        ldy     #jf
        lda     [r6],y
        sta     lf,s
.endmacro

; The run's word at rf against the last run's at kf: on to rpost if they differ.
.macro  SAME rf, kf
        ldy     #rf
        lda     [r4],y
        cmp     kf,s
        bne     rpost
.endmacro

_gs__gsr_rwalk:
        pei     (r4+2)
        pei     (r4)
        pei     (r5+2)
        pei     (r5)
        pei     (r6+2)
        pei     (r6)
        pei     (r7+2)
        pei     (r7)
        phb                     ; the program's data bank, kept for the end
        sta     z:r6
        stx     z:r6+2
        sep     #$20
        .a8
        phb
        pla
        rep     #$20
        .a16
        and     #$00FF
        ldy     #J_PDBR
        sta     [r6],y
        tsc                     ; the walk's words
        sec
        sbc     #FRAME
        tcs
        COPY    J_PITCH, L_PITCH
        COPY    J_TEX, L_TEXLO
        COPY    J_TEX+2, L_TEXHI
        COPY    J_TEXLIM, L_TLIMLO
        COPY    J_TEXLIM+2, L_TLIMHI
        COPY    J_BANKLIM, L_BLIM
        COPY    J_TEXH, L_TEXH
        COPY    J_WIDTH, L_WIDTH
        COPY    J_HMAX, L_HMAX
        COPY    J_VH, L_VH
        COPY    J_BASE, L_BASE
        COPY    J_BANK, L_BANK
        COPY    J_VROW, L_VRLO
        COPY    J_VROW+2, L_VRHI
        COPY    J_RTBL, L_RTLO
        COPY    J_RTBL+2, L_RTHI
        lda     #0
        sta     C_H2,s
        sta     D_H2,s
        sta     K_OK,s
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
        bne     run
        jmp     rok

rbad:   lda     #E_BADARG
        jmp     rexit

run:    ldy     #R_T1           ; t1 at most texh, t0 at most t1
        lda     [r4],y
        cmp     L_TEXH,s
        beq     :+
        bcs     rbad
:       sta     z:r2
        ldy     #R_T0
        lda     [r4],y
        cmp     z:r2
        bcc     :+
        bne     rbad
        jmp     rnext           ; t0 = t1: nothing
:       lda     K_OK,s          ; the last run's post again: its column, height and top as they were
        beq     rpost
        SAME    R_X, K_X
        SAME    R_TEX, K_TLO
        SAME    R_TEX+2, K_THI
        SAME    R_W, K_W
        SAME    R_H, K_H
        SAME    R_TOP, K_TOP
        jmp     rrows

rpost:  lda     #0              ; (r0 and the rest about to change)
        sta     K_OK,s
        ldy     #R_TEX+2        ; the texture column, as a post's
        lda     [r4],y
        cmp     L_TLIMHI,s
        bcc     :+
        bne     rbad
        ldy     #R_TEX
        lda     [r4],y
        cmp     L_TLIMLO,s
        beq     :+
        bcs     rbad
:       ldy     #R_TEX
        lda     [r4],y
        clc
        adc     L_TEXLO,s
        sta     z:r0
        ldy     #R_TEX+2
        lda     [r4],y
        adc     L_TEXHI,s
        sta     z:r0+2
        lda     z:r0
        cmp     L_BLIM,s
        beq     :+
        bcc     :+
        jmp     rbad
:
        ldy     #R_W            ; the columns, as a post's: x to x + w, clipped to 0 and the width
        lda     [r4],y
        bne     :+
        jmp     rnext
:       sta     z:r2
        ldy     #R_X
        lda     [r4],y
        bpl     rxpos
        clc
        adc     z:r2
        bcs     :+
        jmp     rnext
:       bne     :+
        jmp     rnext
:       sta     z:r2
        lda     #0
rxpos:  cmp     L_WIDTH,s
        bcc     :+
        jmp     rnext
:       sta     L_X,s
        eor     #$FFFF
        sec
        adc     L_WIDTH,s
        cmp     z:r2
        bcs     :+
        sta     z:r2
:       lda     z:r2
        sta     L_W,s

        ldy     #R_H            ; h: even, 2 to hmax
        lda     [r4],y
        and     #$FFFE
        bne     :+
        lda     #2
:       cmp     L_HMAX,s
        bcc     :+
        lda     L_HMAX,s
:       asl     a
        sta     L_H2,s
        cmp     C_H2,s
        bne     slook
        jmp     rtop            ; the height looked up last: r1 and what's kept are its

slook:  lda     L_H2,s          ; the scaler: its bank first, its low word once that isn't 0 (as the post walk)
        tay
        iny
        iny
        lda     [r5],y
        and     #$00FF
        bne     :+
        lda     L_H2,s
        tay
        MAKE    _gs__gsr_make
        beq     slook
        jmp     rexit
:       sta     C_SBK,s
        dey
        dey
        lda     [r5],y
        sta     C_SLO,s

rlook:  lda     L_RTLO,s        ; the run table
        sta     z:r1
        lda     L_RTHI,s
        sta     z:r1+2
        lda     L_H2,s
        tay
        lda     [r1],y
        sta     z:r2
        iny
        iny
        lda     [r1],y
        and     #$00FF
        bne     :+
        lda     L_H2,s
        tay
        MAKE    _gs__gsr_rmake
        beq     rlook
        jmp     rexit
:       sta     z:r1+2
        lda     z:r2
        sta     z:r1
        ldy     #RT_R0          ; what the walk reads of it, kept
        lda     [r1],y
        sta     C_R0,s
        ldy     #RT_R1
        lda     [r1],y
        sta     C_R1,s
        ldy     #RT_TOP
        lda     [r1],y
        sta     C_STOP,s
        ldy     #RT_OTEX
        lda     [r1],y
        sta     C_OTEX,s
        lda     C_R0,s          ; off[]'s offset less 2 R0: off[row - R0] at C_OFFB + 2 row
        asl     a
        eor     #$FFFF
        sec
        ldy     #RT_OOFF
        adc     [r1],y
        sta     C_OFFB,s
        lda     L_H2,s
        sta     C_H2,s

rtop:   ldy     #R_TOP          ; the top row: the run's, or the set's
        lda     [r4],y
        sta     K_TOP,s
        cmp     #$8000
        bne     :+
        lda     C_STOP,s
:       sta     L_TOP,s
        ldy     #R_X            ; this run's post, for the next run
        lda     [r4],y
        sta     K_X,s
        ldy     #R_W
        lda     [r4],y
        sta     K_W,s
        ldy     #R_H
        lda     [r4],y
        sta     K_H,s
        ldy     #R_TEX
        lda     [r4],y
        sta     K_TLO,s
        ldy     #R_TEX+2
        lda     [r4],y
        sta     K_THI,s
        lda     #1
        sta     K_OK,s

rrows:  ldy     #R_T0           ; the rows: rf[t0] to rf[t1]
        lda     [r4],y
        asl     a
        adc     #RT_RF
        tay
        lda     [r1],y
        sta     L_A,s
        ldy     #R_T1
        lda     [r4],y
        asl     a
        adc     #RT_RF
        tay
        lda     [r1],y
        sta     L_B,s
        ldy     #R_Y0           ; y0 and y1, taken to 0 to vh
        lda     [r4],y
        bpl     :+
        lda     #0
:       cmp     L_VH,s
        bcc     :+
        lda     L_VH,s
:       sta     L_LO,s
        ldy     #R_Y1
        lda     [r4],y
        bpl     :+
        lda     #0
:       cmp     L_VH,s
        bcc     :+
        lda     L_VH,s
:       sta     L_HI,s
        lda     L_TOP,s         ; clipped to them: top + a at least y0, top + b at most y1
        bmi     rtlo            ; (top below 0: below y0 too)
        cmp     L_HI,s
        bcc     :+
        jmp     rnext           ; at or below y1
:       cmp     L_LO,s
        bcs     rthi
rtlo:   lda     L_LO,s          ; y0 - top: the run's first row at least that
        sec
        sbc     L_TOP,s
        cmp     L_A,s
        bcc     rthi
        sta     L_A,s
rthi:   lda     L_HI,s          ; y1 - top (more than 0: top is above y1)
        sec
        sbc     L_TOP,s
        cmp     L_B,s
        bcs     :+
        sta     L_B,s
:       lda     L_A,s
        cmp     L_B,s
        bcc     :+
        jmp     rnext           ; no row left
:
        sta     L_PA,s          ; split: the scaler's rows, max(a, R0) to min(b, R1), the fast way; the rest plain
        cmp     C_R0,s
        bcs     :+
        lda     C_R0,s
:       sta     z:r2            ; max(a, R0)
        lda     L_B,s
        cmp     C_R1,s
        bcc     :+
        lda     C_R1,s
:       sta     z:r2+2          ; min(b, R1)
        cmp     z:r2
        beq     rallp
        bcc     rallp
        sta     L_QA,s          ; below the scaler's: min(b, R1) to b
        eor     #$FFFF
        sec
        adc     L_B,s
        sta     L_QN,s
        lda     z:r2            ; above them: a to max(a, R0)
        sec
        sbc     L_A,s
        sta     L_PN,s
        lda     z:r2
        sta     L_A,s
        lda     z:r2+2
        sta     L_B,s
        bra     rfast
rallp:  lda     L_B,s           ; none of the scaler's: all the plain way
        sec
        sbc     L_A,s
        sta     L_PN,s
        lda     #0
        sta     L_QN,s
        jmp     rplain

; ---- the fast way --------------------------------------------------------------------------------------------------

rfast:  lda     L_TOP,s         ; X's base: the view's top left + (top - the set's top) * pitch, 24 bits, X its bank
        cmp     C_STOP,s
        bne     :+
        lda     L_BANK,s        ; the set's top: the view's top left
        tax
        lda     L_BASE,s
        bra     rxadd
:       cmp     D_TOP,s
        bne     rdelta
        lda     C_H2,s
        cmp     D_H2,s
        bne     rdelta
        lda     D_XBK,s         ; the last sum's height and top
        tax
        lda     D_XLO,s
        bra     rxadd
rdelta: lda     L_VRLO,s        ; vrow[top + a] - vrow[a + the set's top]
        sta     z:r2
        lda     L_VRHI,s
        sta     z:r2+2
        lda     L_TOP,s
        clc
        adc     L_A,s
        asl     a
        tay
        lda     [r2],y
        sta     L_BLO,s
        lda     C_STOP,s
        clc
        adc     L_A,s
        asl     a
        tay
        lda     [r2],y
        sta     L_BHI,s
        lda     L_BANK,s
        tax
        lda     L_BASE,s
        clc
        adc     L_BLO,s
        bcc     :+
        inx
:       sec
        sbc     L_BHI,s
        bcs     :+
        dex
:       sta     D_XLO,s
        txa
        sta     D_XBK,s
        lda     L_TOP,s
        sta     D_TOP,s
        lda     C_H2,s
        sta     D_H2,s
        lda     D_XLO,s
rxadd:  clc                     ; + x
        adc     L_X,s
        bcc     :+
        inx
:       sta     L_BLO,s
        txa
        sta     L_BHI,s

        lda     L_A,s           ; the entry: row a's store, at off[a + 1 - R0] - 3
        asl     a
        adc     C_OFFB,s
        tay
        iny
        iny
        lda     [r1],y
        clc
        adc     C_SLO,s
        sec
        sbc     #3
        sta     z:r3
        lda     C_SBK,s
        sta     z:r3+2
        lda     L_B,s           ; the patch, unless b is R1 (the scaler's own RTL): row b's first byte, off[b - R0]
        cmp     C_R1,s
        beq     rnopat
        asl     a
        adc     C_OFFB,s
        tay
        lda     [r1],y
        sec                     ; (+1: the entry is the scaler's address less one)
        adc     C_SLO,s
        sta     L_PAT,s
        sta     z:r2
        lda     C_SBK,s
        sta     z:r2+2
        sep     #$20
        .a8
        lda     [r2]
        sta     L_SAV,s
        lda     #$6B
        sta     [r2]
        rep     #$20
        .a16
rnopat: lda     L_A,s           ; row a's texel
        clc
        adc     C_OTEX,s
        tay
        lda     [r1],y
        and     #$00FF
        sta     z:r2
        lda     L_W,s
        sta     z:r7+2
        lda     L_BLO,s
        tax
        sep     #$20
        .a8
        lda     L_BHI,s
        pha
        plb
fcol:   phk                     ; back to fret
        per     fret-1
        pei     (r3+1)          ; into the scaler at row a's store
        lda     z:r3
        pha
        ldy     z:r2            ; row a's texel
        lda     [r0],y
        rtl
fret:   inx
        bne     :+
        phb                     ; (the column's offset past the bank: the next bank)
        pla
        inc     a
        pha
        plb
:       rep     #$20
        .a16
        dec     z:r7+2
        sep     #$20
        .a8
        bne     fcol
        rep     #$20
        .a16
        lda     L_B,s           ; the byte put back
        cmp     C_R1,s
        beq     rmore
        lda     L_PAT,s
        sta     z:r2
        lda     C_SBK,s
        sta     z:r2+2
        sep     #$20
        .a8
        lda     L_SAV,s
        sta     [r2]
        rep     #$20
        .a16

; ---- the plain way -------------------------------------------------------------------------------------------------

rmore:  lda     L_PN,s          ; rows left for it: above the scaler's, then below
        bne     rplain
        lda     L_QN,s
        bne     :+
        jmp     rnext
:       sta     L_PN,s
        lda     L_QA,s
        sta     L_PA,s
        lda     #0
        sta     L_QN,s
rplain: lda     L_VRLO,s        ; the first address in the view's bank: its top left + x + vrow[top + pa]
        sta     z:r2
        lda     L_VRHI,s
        sta     z:r2+2
        lda     L_TOP,s
        clc
        adc     L_PA,s
        asl     a
        tay
        lda     [r2],y
        clc
        adc     L_BASE,s
        clc
        adc     L_X,s
        sta     L_BLO,s
        lda     z:r1            ; r2: tex[pa], in the run table
        clc
        adc     C_OTEX,s
        clc
        adc     L_PA,s
        sta     z:r2
        lda     z:r1+2
        sta     z:r2+2
        lda     L_PITCH,s       ; r3: the pitch, and the rows
        sta     z:r3
        lda     L_PN,s
        sta     z:r3+2
        lda     #0
        sta     L_PN,s
        lda     L_W,s
        sta     z:r7+2
        sep     #$20
        .a8
        lda     L_BANK,s
        pha
        plb
        rep     #$20
        .a16
pcol:   lda     L_BLO,s
        tax
        ldy     #0
        clc                     ; (and after, cpy's: Y below the rows)
prow:   phy
        lda     [r2],y          ; the row's texel
        and     #$00FF
        tay
        sep     #$20
        .a8
        lda     [r0],y
        sta     a:0,x
        rep     #$20
        .a16
        txa
        adc     z:r3
        tax
        ply
        iny
        cpy     z:r3+2
        bne     prow
        lda     L_BLO,s         ; the next column
        inc     a
        sta     L_BLO,s
        dec     z:r7+2
        bne     pcol
        jmp     rmore

rnext:  lda     z:r4            ; the next run
        clc
        adc     #R_SIZE
        sta     z:r4
        bcc     :+
        inc     z:r4+2
:       dec     z:r7
        beq     rok
        jmp     run

rok:    lda     #0
rexit:  tax                     ; the error, while the walk's words go
        tsc
        clc
        adc     #FRAME
        tcs
        txa
        pha
        ldy     #J_N            ; the runs walked: n less those left
        lda     [r6],y
        sec
        sbc     z:r7
        ldy     #J_DONE
        sta     [r6],y
        ply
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
