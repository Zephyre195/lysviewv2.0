@ mem.S - memcpy, memset and memmove for the H.264 decoder on the unit (Cortex-A9, NEON, Thumb-2, AAPCS). Written for this layer:
@ FFmpeg has no memory routines of its own, it calls the C library's. The C ones of crt0.c copy a byte at a time.
@ vld1.8 and vst1.8 take any address (the unit traps unaligned word accesses, these are byte-sized), so no alignment is needed to
@ start with. Copies of 32 bytes and more write whole 32-byte blocks (a cache line on the Cortex-A9) from a 32-byte boundary; the
@ first and last 32 bytes (or 16, 8) are moved first, which covers whatever the block loop leaves out, including the 0-31 bytes
@ before the boundary. Only r0-r3, r12, d0-d7 are used, so r4-r11 and d8-d15 are never touched and nothing is saved.
@ Each returns its destination, which is in r0 when it is called.
@ memmove copies upwards when the destination is below the source, else downwards, a byte at a time: a block copy that began at
@ the top would overwrite source bytes it still has to read. It is used for a few pointers only (h264_refs.c).
@ shortcut: a byte at a time when the areas overlap; at most 32 pointers (128 bytes) a call. Upgrade to NEON if memmove moves more.

	.syntax unified
	.thumb
	.text

	.globl h264_memcpy
	.thumb_func
h264_memcpy:
	cmp	r2, #32
	bhs	copy_big
	cmp	r2, #16
	bhs	copy_mid
	cmp	r2, #8
	bhs	copy_half
	mov	r3, r0                  @ under 8 bytes: one at a time
copy_bytes:
	cbz	r2, copy_done
	ldrb	r12, [r1], #1
	strb	r12, [r3], #1
	subs	r2, r2, #1
	b	copy_bytes
copy_half:                          @ 8 to 15 bytes: two 8-byte moves, the second one ending at the last byte
	add	r3, r1, r2
	add	r12, r0, r2
	sub	r3, r3, #8
	sub	r12, r12, #8
	vld1.8	{d0}, [r1]
	vld1.8	{d1}, [r3]
	vst1.8	{d0}, [r0]
	vst1.8	{d1}, [r12]
copy_done:
	bx	lr
copy_mid:                           @ 16 to 31 bytes: the same with 16-byte moves
	add	r3, r1, r2
	add	r12, r0, r2
	sub	r3, r3, #16
	sub	r12, r12, #16
	vld1.8	{q0}, [r1]
	vld1.8	{q1}, [r3]
	vst1.8	{q0}, [r0]
	vst1.8	{q1}, [r12]
	bx	lr
copy_big:                           @ 32 bytes and more
	vld1.8	{d0-d3}, [r1]           @ the first 32 bytes, and the last 32 (they may overlap the middle, which is copied again)
	add	r3, r1, r2
	sub	r3, r3, #32
	vld1.8	{d4-d7}, [r3]
	add	r12, r0, r2
	sub	r12, r12, #32           @ r12: where the last 32 bytes go, and the last block that the loop may write
	vst1.8	{d0-d3}, [r0]
	vst1.8	{d4-d7}, [r12]
	add	r3, r0, #32             @ r3: the first 32-byte boundary after the first block
	bic	r3, r3, #31
	sub	r2, r3, r0              @ the source moves on by as much as the destination does
	add	r1, r1, r2
copy_loop:
	cmp	r3, r12
	bhi	copy_done               @ the next block would go past the end
	vld1.8	{d0-d3}, [r1]!
	vst1.8	{d0-d3}, [r3:256]!
	b	copy_loop

	.globl h264_memset
	.thumb_func
h264_memset:
	vdup.8	q0, r1                  @ the byte in all 16 lanes
	cmp	r2, #32
	bhs	set_big
	cmp	r2, #16
	bhs	set_mid
	cmp	r2, #8
	bhs	set_half
	mov	r3, r0
set_bytes:
	cbz	r2, set_done
	strb	r1, [r3], #1
	subs	r2, r2, #1
	b	set_bytes
set_half:
	add	r3, r0, r2
	sub	r3, r3, #8
	vst1.8	{d0}, [r0]
	vst1.8	{d0}, [r3]
set_done:
	bx	lr
set_mid:
	add	r3, r0, r2
	sub	r3, r3, #16
	vst1.8	{q0}, [r0]
	vst1.8	{q0}, [r3]
	bx	lr
set_big:
	vmov	q1, q0
	vst1.8	{d0-d3}, [r0]           @ the first 32 bytes, and the last 32
	add	r3, r0, r2
	sub	r3, r3, #32
	vst1.8	{d0-d3}, [r3]
	add	r12, r0, #32            @ the 32-byte blocks in between, from the first boundary; the last one must end by r3
	bic	r12, r12, #31
set_loop:
	cmp	r12, r3
	bhi	set_done
	vst1.8	{d0-d3}, [r12:256]!
	b	set_loop

	.globl h264_memmove
	.thumb_func
h264_memmove:
	cmp	r0, r1
	bls	move_up                 @ destination below the source (or the same): upwards is safe
	add	r3, r1, r2
	cmp	r0, r3
	bhs	h264_memcpy             @ no overlap at all
	mov	r3, r0                  @ the destination is inside the source: downwards from the end
move_down:
	subs	r2, r2, #1
	bmi	move_done
	ldrb	r12, [r1, r2]
	strb	r12, [r3, r2]
	b	move_down
move_up:
	mov	r3, r0
move_forward:
	cbz	r2, move_done
	ldrb	r12, [r1], #1
	strb	r12, [r3], #1
	subs	r2, r2, #1
	b	move_forward
move_done:
	bx	lr
