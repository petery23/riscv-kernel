/* switch.S - context switch between two kernel tasks: saves only the
 * callee-saved registers (ra, sp, s0-s11) of the current task and
 * restores the next's. Everything else is caller-saved by the normal
 * C ABI, and swtch() is only ever reached through a real function call
 * (scheduler_start()/scheduler_tick() in task.c), so the compiler has
 * already spilled anything else the caller still needed. */

.section .text
.global swtch
# void swtch(struct context *old, struct context *new)
# a0 = &old, a1 = &new (field order: ra, sp, s0..s11 - must match
# struct context in task.h)
swtch:
	sd ra,   0(a0)
	sd sp,   8(a0)
	sd s0,  16(a0)
	sd s1,  24(a0)
	sd s2,  32(a0)
	sd s3,  40(a0)
	sd s4,  48(a0)
	sd s5,  56(a0)
	sd s6,  64(a0)
	sd s7,  72(a0)
	sd s8,  80(a0)
	sd s9,  88(a0)
	sd s10, 96(a0)
	sd s11,104(a0)

	ld ra,   0(a1)
	ld sp,   8(a1)
	ld s0,  16(a1)
	ld s1,  24(a1)
	ld s2,  32(a1)
	ld s3,  40(a1)
	ld s4,  48(a1)
	ld s5,  56(a1)
	ld s6,  64(a1)
	ld s7,  72(a1)
	ld s8,  80(a1)
	ld s9,  88(a1)
	ld s10, 96(a1)
	ld s11,104(a1)

	ret
