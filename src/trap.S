/* trap.S - M-mode trap entry/exit. Saves the full integer register file
 * (everything except x0 and x2/sp, which is implicitly restored by
 * popping the frame) onto the interrupted code's own stack, calls the C
 * dispatcher with mcause/mepc/mtval, restores registers, and mret's
 * back to exactly where the trap fired. */

.section .text
.align 4
.global mtrap_vector
mtrap_vector:
	addi sp, sp, -240
	sd x1,   0(sp)
	sd x3,   8(sp)
	sd x4,  16(sp)
	sd x5,  24(sp)
	sd x6,  32(sp)
	sd x7,  40(sp)
	sd x8,  48(sp)
	sd x9,  56(sp)
	sd x10, 64(sp)
	sd x11, 72(sp)
	sd x12, 80(sp)
	sd x13, 88(sp)
	sd x14, 96(sp)
	sd x15,104(sp)
	sd x16,112(sp)
	sd x17,120(sp)
	sd x18,128(sp)
	sd x19,136(sp)
	sd x20,144(sp)
	sd x21,152(sp)
	sd x22,160(sp)
	sd x23,168(sp)
	sd x24,176(sp)
	sd x25,184(sp)
	sd x26,192(sp)
	sd x27,200(sp)
	sd x28,208(sp)
	sd x29,216(sp)
	sd x30,224(sp)
	sd x31,232(sp)

	csrr a0, mcause
	csrr a1, mepc
	csrr a2, mtval
	call trap_handler_m

	ld x1,   0(sp)
	ld x3,   8(sp)
	ld x4,  16(sp)
	ld x5,  24(sp)
	ld x6,  32(sp)
	ld x7,  40(sp)
	ld x8,  48(sp)
	ld x9,  56(sp)
	ld x10, 64(sp)
	ld x11, 72(sp)
	ld x12, 80(sp)
	ld x13, 88(sp)
	ld x14, 96(sp)
	ld x15,104(sp)
	ld x16,112(sp)
	ld x17,120(sp)
	ld x18,128(sp)
	ld x19,136(sp)
	ld x20,144(sp)
	ld x21,152(sp)
	ld x22,160(sp)
	ld x23,168(sp)
	ld x24,176(sp)
	ld x25,184(sp)
	ld x26,192(sp)
	ld x27,200(sp)
	ld x28,208(sp)
	ld x29,216(sp)
	ld x30,224(sp)
	ld x31,232(sp)
	addi sp, sp, 240

	mret

/* strap_vector - the S-mode counterpart of mtrap_vector above, with one
 * extra wrinkle: Milestone 5's scheduler_tick() can swtch() away in the
 * middle of handling a trap, suspending this exact call chain (still
 * sitting on this task's stack) until some *later* tick swtch()es back
 * into it - by which point other tasks' own traps have very likely run
 * and overwritten the live sepc/sstatus CSRs with their own values.
 * Unlike mtrap_vector (which always mrets before anything else can
 * intervene), sepc/sstatus can't just be read/written directly here -
 * they have to live in this frame, saved and restored per-task, same
 * as the GPRs. trap_handler_s gets a pointer to the saved sepc slot
 * (a3) so the page-fault recovery case can still redirect the resume
 * address. */
.align 4
.global strap_vector
strap_vector:
	addi sp, sp, -256
	sd x1,   0(sp)
	sd x3,   8(sp)
	sd x4,  16(sp)
	sd x5,  24(sp)
	sd x6,  32(sp)
	sd x7,  40(sp)
	sd x8,  48(sp)
	sd x9,  56(sp)
	sd x10, 64(sp)
	sd x11, 72(sp)
	sd x12, 80(sp)
	sd x13, 88(sp)
	sd x14, 96(sp)
	sd x15,104(sp)
	sd x16,112(sp)
	sd x17,120(sp)
	sd x18,128(sp)
	sd x19,136(sp)
	sd x20,144(sp)
	sd x21,152(sp)
	sd x22,160(sp)
	sd x23,168(sp)
	sd x24,176(sp)
	sd x25,184(sp)
	sd x26,192(sp)
	sd x27,200(sp)
	sd x28,208(sp)
	sd x29,216(sp)
	sd x30,224(sp)
	sd x31,232(sp)

	csrr a0, scause
	csrr a1, sepc
	csrr a2, stval
	sd a1, 240(sp)          # saved sepc slot (trap_handler_s may rewrite it)
	csrr t0, sstatus
	sd t0, 248(sp)          # saved sstatus slot

	addi a3, sp, 240        # &saved sepc, for page-fault recovery
	call trap_handler_s

	ld t0, 248(sp)
	csrw sstatus, t0
	ld t0, 240(sp)
	csrw sepc, t0

	ld x1,   0(sp)
	ld x3,   8(sp)
	ld x4,  16(sp)
	ld x5,  24(sp)
	ld x6,  32(sp)
	ld x7,  40(sp)
	ld x8,  48(sp)
	ld x9,  56(sp)
	ld x10, 64(sp)
	ld x11, 72(sp)
	ld x12, 80(sp)
	ld x13, 88(sp)
	ld x14, 96(sp)
	ld x15,104(sp)
	ld x16,112(sp)
	ld x17,120(sp)
	ld x18,128(sp)
	ld x19,136(sp)
	ld x20,144(sp)
	ld x21,152(sp)
	ld x22,160(sp)
	ld x23,168(sp)
	ld x24,176(sp)
	ld x25,184(sp)
	ld x26,192(sp)
	ld x27,200(sp)
	ld x28,208(sp)
	ld x29,216(sp)
	ld x30,224(sp)
	ld x31,232(sp)
	addi sp, sp, 256

	sret
