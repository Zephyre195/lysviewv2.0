@ cabac_arm.S - the significance map of a residual block, Thumb-2 (AAPCS), in place of the loops of FFmpeg's h264_cabac.c for the two hooks
@ decode_significance and decode_significance_8x8 (cabac_arm.h). The loops are FFmpeg's DECODE_SIGNIFICANCE (LGPL 2.1 or later), with the
@ bins done here as get_cabac_inline_arm does them, so the state, low, range and stream are the same as with the C code.
@   int ihu_cabac_sig4(CABACContext *c, int max_coeff, uint8_t *sig, int *index, intptr_t last_minus_sig)
@   int ihu_cabac_sig8(CABACContext *c, uint8_t *sig, int *index, uint8_t *last, const uint8_t *sig_off)
@ Both put the positions of the coefficients in index and return how many there are. c is a copy the caller made: its low, range, bytestream
@ and bytestream_end are read here and the first three are written back. The refill stops 8 to 9 bytes past the end (see cabac_arm.h).
	.syntax unified
	.thumb
	.text

@ one bin with the state at base + off, the bin in bit 0 of r12. next: a register with the tables + 1152 (the MPS table), or nothing.
@ Between bins range is 256..510, so range >> 6 is 4..7 and the LPS table at 512 is reached from the tables without a sum.
.macro BIN base, off, next
        ldrb    r12, [\base, \off]
        lsr     r4, r1, #6
        add     lr, r12, r4, lsl #7
        ldrb    lr, [r3, lr]
        sub     r4, r1, lr
        cmp     r0, r4, lsl #17
        itte    hi
        subhi   r0, r0, r4, lsl #17
        mvnhi   r12, r12
        movls   lr, r4
        ldrb    r4, [r3, lr]
        lsl     r1, lr, r4
        lsl     r0, r0, r4
.ifc \next,
        add     lr, r3, r12
        ldrb    lr, [lr, #1152]
.else
        ldrb    lr, [\next, r12]
.endif
        strb    lr, [\base, \off]
        lsls    r4, r0, #16
        bne     9f
        ldrh    r4, [r2]                @ two bytes more, unless it is 8 past the end: then the same two again
        ldr     lr, [sp]                @ the copy of c is saved at sp, its bytestream_end is at 16
        ldr     lr, [lr, #16]
        add     lr, lr, #8
        cmp     r2, lr
        it      lo
        addlo   r2, r2, #2
        sub     lr, r0, #1
        eor     lr, r0, lr
        rev     r4, r4
        lsr     lr, lr, #15
        lsr     r4, r4, #15
        ldrb    lr, [r3, lr]
        sub     r4, r4, #0x10000
        add     r4, r4, #1
        rsb     lr, lr, #7
        lsl     r4, r4, lr
        add     r0, r0, r4
9:
.endm

        .globl  ihu_cabac_sig4
#ifdef __ELF__
        .type   ihu_cabac_sig4, %function   @ so that the cost counts and the debugger name it
#endif
        .thumb_func
ihu_cabac_sig4:
        push    {r0, r4-r11, lr}        @ c is at sp, the fifth argument at sp + 40
        ldr     r6, [sp, #40]
        sub     r10, r1, #1             @ so many flags: the last coefficient has none
        add     r5, r2, r10
        add     r6, r5, r6              @ the last flags are last_minus_sig further on
        rsb     r7, r10, #0             @ index runs -n .. -1 over the flags
        mov     r8, r3                  @ where the positions go
        mov     r9, r3
        ldr     r2, [r0, #12]           @ the stream, range and low of c
        ldr     r1, [r0, #4]
        ldr     r0, [r0]
        ldr     r3, =ff_h264_cabac_tables
        add     r11, r3, #1152
1:      BIN     r5, r7, r11
        tst     r12, #1
        bne     3f
2:      adds    r7, r7, #1
        bne     1b
        str     r10, [r8], #4           @ all gone through without an end: the last one is there
        b       5f
3:      add     r4, r7, r10
        str     r4, [r8], #4
        BIN     r6, r7, r11
        tst     r12, #1
        beq     2b
5:      pop     {r4}
        str     r0, [r4]
        str     r1, [r4, #4]
        str     r2, [r4, #12]
        sub     r0, r8, r9
        lsr     r0, r0, #2
        pop     {r4-r11, pc}
#ifdef __ELF__
        .size   ihu_cabac_sig4, .-ihu_cabac_sig4
#endif

        .globl  ihu_cabac_sig8
#ifdef __ELF__
        .type   ihu_cabac_sig8, %function
#endif
        .thumb_func
ihu_cabac_sig8:
        push    {r0, r2, r4-r11, lr}    @ c is at sp, index at sp + 4, the fifth argument at sp + 44
        ldr     r9, [sp, #44]
        mov     r5, r1
        mov     r6, r3
        mov     r8, r2
        add     r9, r9, #63
        ldr     r2, [r0, #12]
        ldr     r1, [r0, #4]
        ldr     r0, [r0]
        ldr     r3, =ff_h264_cabac_tables
        add     r10, r3, #1280
        add     r10, r10, #63           @ the state of the last flag comes from the table of 8x8 blocks
        mvn     r7, #62                 @ -63 .. -1
1:      ldrb    r11, [r9, r7]
        BIN     r5, r11
        tst     r12, #1
        bne     3f
2:      adds    r7, r7, #1
        bne     1b
        mov     r4, #63
        str     r4, [r8], #4
        b       5f
3:      ldrb    r11, [r10, r7]
        add     r4, r7, #63
        str     r4, [r8], #4
        BIN     r6, r11
        tst     r12, #1
        beq     2b
5:      pop     {r4, r5}
        str     r0, [r4]
        str     r1, [r4, #4]
        str     r2, [r4, #12]
        sub     r0, r8, r5
        lsr     r0, r0, #2
        pop     {r4-r11, pc}
#ifdef __ELF__
        .size   ihu_cabac_sig8, .-ihu_cabac_sig8
#endif
        .ltorg
