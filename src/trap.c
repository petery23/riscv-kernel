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

/* trap_handler_s - S-mode trap dispatch (Milestone 4). Only page faults
 * are expected here (medeleg only delegates those); catch them, print
 * the required marker, and recover by skipping the faulting
 * instruction. Every demo load/store that is meant to fault is written
 * with ".option norvc" around it precisely so this "+4" is always
 * correct (see kmain.c's demo_m4_paging()). Anything else is an
 * unexpected exception - fatal, same as trap_handler_m. */
void trap_handler_s(uint64_t cause, uint64_t epc, uint64_t tval)
{
	uint64_t code = cause & CAUSE_CODE_MASK;
	int is_interrupt = (cause & CAUSE_INTERRUPT_BIT) != 0;

	if (!is_interrupt && (code == EXC_INSN_PAGE_FAULT ||
			       code == EXC_LOAD_PAGE_FAULT ||
			       code == EXC_STORE_PAGE_FAULT)) {
		kprintf("PAGE FAULT CAUGHT\n");
		uint64_t resume = epc + 4;
		__asm__ volatile("csrw sepc, %0" ::"r"(resume));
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
