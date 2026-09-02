/* trap.c - M-mode trap dispatch. Machine-timer interrupts are routed to
 * timer_on_interrupt(); anything else is an unexpected exception, which
 * we treat as fatal since a bare-metal kernel has nowhere else to send
 * it - print a diagnostic and halt. */
#include "trap.h"
#include "timer.h"
#include "uart.h"
#include <stdint.h>

#define CAUSE_INTERRUPT_BIT (1UL << 63)
#define CAUSE_CODE_MASK     0x7fffffffffffffffUL
#define IRQ_M_TIMER         7

#define EXC_INSN_PAGE_FAULT  12
#define EXC_LOAD_PAGE_FAULT  13
#define EXC_STORE_PAGE_FAULT 15

#define IRQ_S_SOFT  1
#define SIP_SSIP    (1UL << 1)

void trap_handler_m(uint64_t cause, uint64_t epc, uint64_t tval)
{
	if ((cause & CAUSE_INTERRUPT_BIT) &&
	    (cause & CAUSE_CODE_MASK) == IRQ_M_TIMER) {
		timer_on_interrupt();
		return;
	}

	kprintf("unexpected exception: cause=%x epc=%p tval=%p\n",
		(unsigned int)(cause & CAUSE_CODE_MASK), (void *)epc,
		(void *)tval);
	for (;;)
		__asm__ volatile("wfi");
}

void trap_init(void)
{
	extern void mtrap_vector(void);
	uint64_t addr = (uint64_t)&mtrap_vector;

	__asm__ volatile("csrw mtvec, %0" ::"r"(addr));
}

/* trap_handler_s - S-mode trap dispatch. Two expected cases:
 *  - a page fault (Milestone 4; medeleg only delegates the three page
 *    fault causes): print the required marker and recover by skipping
 *    the faulting instruction. Every demo load/store that is meant to
 *    fault is written with ".option norvc" around it precisely so this
 *    "+4" is always correct (see kmain.c's demo_m4_paging()).
 *  - a supervisor software interrupt (Milestone 5; injected by
 *    trap_handler_m below to forward the machine timer tick into
 *    S-mode - see timer.c): clear it and hand off to the scheduler.
 *
 * epc_slot points at strap_vector's saved-sepc stack slot, not the live
 * sepc CSR. That matters once tasks exist (M5): scheduler_tick() can
 * swtch() away in the middle of handling a trap, suspending this whole
 * call chain on the interrupted task's own stack until some later tick
 * swtch()es back into it - by which point other tasks' own traps have
 * very likely run and overwritten the live sepc CSR with their own
 * value. Writing through epc_slot instead updates only this task's own
 * saved frame, which strap_vector's epilogue restores into sepc right
 * before its sret, however much later that turns out to be.
 *
 * Anything else is an unexpected exception - fatal, same as
 * trap_handler_m. */
void trap_handler_s(uint64_t cause, uint64_t epc, uint64_t tval,
		     uint64_t *epc_slot)
{
	uint64_t code = cause & CAUSE_CODE_MASK;
	int is_interrupt = (cause & CAUSE_INTERRUPT_BIT) != 0;

	if (is_interrupt && code == IRQ_S_SOFT) {
		__asm__ volatile("csrc sip, %0" ::"r"((uint64_t)SIP_SSIP));
		extern void scheduler_tick(void);
		scheduler_tick();
		return;
	}

	if (!is_interrupt && (code == EXC_INSN_PAGE_FAULT ||
			       code == EXC_LOAD_PAGE_FAULT ||
			       code == EXC_STORE_PAGE_FAULT)) {
		kprintf("PAGE FAULT CAUGHT\n");
		*epc_slot = epc + 4;
		return;
	}

	kprintf("unexpected exception: cause=%x epc=%p tval=%p\n",
		(unsigned int)code, (void *)epc, (void *)tval);
	for (;;)
		__asm__ volatile("wfi");
}

#define MEDELEG_INSN_PAGE_FAULT  (1UL << EXC_INSN_PAGE_FAULT)
#define MEDELEG_LOAD_PAGE_FAULT  (1UL << EXC_LOAD_PAGE_FAULT)
#define MEDELEG_STORE_PAGE_FAULT (1UL << EXC_STORE_PAGE_FAULT)

void trap_setup_smode(void)
{
	extern void strap_vector(void);
	uint64_t addr = (uint64_t)&strap_vector;
	__asm__ volatile("csrw stvec, %0" ::"r"(addr));

	uint64_t medeleg;
	__asm__ volatile("csrr %0, medeleg" : "=r"(medeleg));
	medeleg |= MEDELEG_INSN_PAGE_FAULT | MEDELEG_LOAD_PAGE_FAULT |
		   MEDELEG_STORE_PAGE_FAULT;
	__asm__ volatile("csrw medeleg, %0" ::"r"(medeleg));

	/* mideleg is M-mode-only, so this has to happen here even though
	 * it's not used until Milestone 5: delegate supervisor software
	 * interrupts to S-mode so the fake "timer tick" trap_handler_m
	 * injects via sip.SSIP (machine timer interrupts themselves can
	 * never be delegated) traps straight to strap_vector. */
	uint64_t mideleg;
	__asm__ volatile("csrr %0, mideleg" : "=r"(mideleg));
	mideleg |= SIP_SSIP;
	__asm__ volatile("csrw mideleg, %0" ::"r"(mideleg));

	/* Without at least one active PMP (Physical Memory Protection)
	 * entry, the privileged spec has S/U-mode access to memory fail
	 * by default even though M-mode always has full access - only
	 * M-mode ever saw this trap.S/vm.c code work without it. One
	 * TOR entry from address 0 up to the top of the 56-bit physical
	 * address space, RWX, grants S-mode the same full access M-mode
	 * always had. */
	uint64_t pmpaddr0 = 0x3fffffffffffffULL;
	__asm__ volatile("csrw pmpaddr0, %0" ::"r"(pmpaddr0));
	uint64_t pmpcfg0 = 0xfUL; /* R|W|X, A=TOR */
	__asm__ volatile("csrw pmpcfg0, %0" ::"r"(pmpcfg0));
}

#define MSTATUS_MPP_MASK (3UL << 11)
#define MSTATUS_MPP_S    (1UL << 11)

void enter_smode(void (*entry)(void))
{
	uint64_t mstatus;
	__asm__ volatile("csrr %0, mstatus" : "=r"(mstatus));
	mstatus = (mstatus & ~MSTATUS_MPP_MASK) | MSTATUS_MPP_S;
	__asm__ volatile("csrw mstatus, %0" ::"r"(mstatus));

	uint64_t target = (uint64_t)entry;
	__asm__ volatile("csrw mepc, %0" ::"r"(target));

	__asm__ volatile("mret");
	__builtin_unreachable();
}
