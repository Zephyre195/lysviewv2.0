@ arm.S - the setjmp and longjmp of h264.c for the device (Thumb-2, AAPCS): an abort in the decoder comes back to a worker's jump point.
@ What must survive is the callee-saved set: r4-r11, sp, lr and, because the worker's own code may keep values in them, d8-d15.
	.syntax unified
	.thumb
	.text

	.globl h264_setjmp
	.thumb_func
h264_setjmp:
	stmia r0!, {r4-r11}
	mov r1, sp
	str r1, [r0], #4
	str lr, [r0], #4
	vstmia r0!, {d8-d15}
	movs r0, #0
	bx lr

	.globl h264_longjmp
	.thumb_func
h264_longjmp:
	ldmia r0!, {r4-r11}
	ldr r1, [r0], #4
	mov sp, r1
	ldr lr, [r0], #4
	vldmia r0!, {d8-d15}
	movs r0, #1
	bx lr
