/* trap.c - M-mode trap dispatch. Machine-timer interrupts are routed to
 * timer_on_interrupt(); anything else is an unexpected exception, which
 * we treat as fatal since a bare-metal kernel has nowhere else to send
 * it - print a diagnostic and halt. */
#include "trap.h"
#include "timer.h"
#include "uart.h"
#include <stdint.h>

#define MCAUSE_INTERRUPT_BIT (1UL << 63)
#define MCAUSE_CODE_MASK     0x7fffffffffffffffUL
#define IRQ_M_TIMER          7

void trap_handler_m(uint64_t cause, uint64_t epc, uint64_t tval)
{
	if ((cause & MCAUSE_INTERRUPT_BIT) &&
	    (cause & MCAUSE_CODE_MASK) == IRQ_M_TIMER) {
		timer_on_interrupt();
		return;
	}

	kprintf("unexpected exception: cause=%x epc=%p tval=%p\n",
		(unsigned int)(cause & MCAUSE_CODE_MASK), (void *)epc,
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
