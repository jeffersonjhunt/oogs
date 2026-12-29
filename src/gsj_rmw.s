; gsj_rmw.s: the jobs' locked instructions (gsj.c), in ca65 to OOCC's calling convention (oocc's spec/abi-65816.md: the
; LARGE model). The card makes a memory TSB, TRB, INC or DEC one locked step across the CPUs (8 bits: the oocs wiki's
; "OODOS threads and OOGS jobs", section 4).
;
; unsigned gs__gsj_rmw(volatile uint8_t *b, unsigned op): the byte at b (24 bits: any bank, bank 0's own pages
; too) changed by one locked instruction, op's high byte its opcode (TSB, TRB, INC or DEC, absolute) and its low byte
; the mask in A (TSB's and TRB's). 1 if the instruction left Z set, else 0: for TSB, none of the mask's bits was set
; before (the caller took them); for DEC, the byte came to 0.
;
; Those instructions have no long mode, so the byte is reached by its absolute address through the data bank: the
; instruction and an RTL are put on the caller's stack (bank 0, the thread's own) and run there with DBR the byte's
; bank. DBR and D kept; A, X, Y, r0 scratch.
;
; Copyright (c) 2026 Jefferson J. Hunt. MIT licence (LICENSE).

        .setcpu "65816"
        .a16
        .i16

        .export _gs__gsj_rmw

r0      = $00
OP_RTL  = $6B

        .segment "LIBCODE2"

_gs__gsj_rmw:
        sta     z:r0            ; the byte's address
        stx     z:r0+2
        lda     4,s             ; the opcode and the mask
        tay
        phb
        sep     #$20
        .a8
        lda     z:r0+2
        pha
        plb                     ; DBR the byte's bank
        rep     #$20
        .a16
        lda     z:r0+1          ; the code, its last bytes pushed first: the address's high byte, then RTL
        and     #$00FF
        ora     #OP_RTL * $100
        pha
        lda     z:r0            ; then the opcode, then the address's low byte
        xba
        and     #$FF00
        sta     z:r0
        tya
        xba
        and     #$00FF
        ora     z:r0
        pha
        phk                     ; the code's RTL comes back to back
        per     back-1
        sep     #$20
        .a8
        lda     #0              ; and this RTL goes into the code, in bank 0: its address less one
        pha
        rep     #$20
        .a16
        tsc
        clc
        adc     #4
        pha
        sep     #$20
        .a8
        tya                     ; A: the mask (8 bits, as the instruction is)
        rtl
back:   beq     zero            ; Z as the instruction left it
        lda     #0
        bra     out
zero:   lda     #1
out:    rep     #$20
        .a16
        and     #$00FF
        plx                     ; the code taken off the stack
        plx
        plb
        rtl
