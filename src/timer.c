/* timer.c - CLINT machine-timer driver for QEMU virt (hart 0). mtime and
 * mtimecmp are plain memory-mapped 64-bit counters; there is no separate
 * "ack" step, so rearming for the next tick is just writing a new
 * mtimecmp deadline. */
#include "timer.h"
#include <stdint.h>

#define CLINT_MTIME    (*(volatile uint64_t *)0x0200BFF8UL)
#define CLINT_MTIMECMP (*(volatile uint64_t *)0x02004000UL)

#define MIE_MTIE_BIT     (1UL << 7)
#define MSTATUS_MIE_BIT  (1UL << 3)

/* QEMU virt's CLINT ticks at 10MHz (its fixed device-tree timebase-frequency). */
#define TIMER_FREQ_HZ    10000000UL
#define TICK_INTERVAL_MS 100UL
#define TICK_INTERVAL    (TIMER_FREQ_HZ / 1000UL * TICK_INTERVAL_MS)

static timer_callback_t g_callback = 0;
static int g_forward_to_smode = 0;

#define SIP_SSIP (1UL << 1)

static void timer_arm_next(void)
{
	CLINT_MTIMECMP = CLINT_MTIME + TICK_INTERVAL;
}

void timer_reenable(void)
{
	uint64_t mie, mstatus;

	timer_arm_next();

	__asm__ volatile("csrr %0, mie" : "=r"(mie));
	mie |= MIE_MTIE_BIT;
	__asm__ volatile("csrw mie, %0" ::"r"(mie));

	__asm__ volatile("csrr %0, mstatus" : "=r"(mstatus));
	mstatus |= MSTATUS_MIE_BIT;
	__asm__ volatile("csrw mstatus, %0" ::"r"(mstatus));
}

void timer_init(timer_callback_t cb)
{
	g_callback = cb;
	timer_reenable();
}

void timer_stop(void)
{
	uint64_t mie;

	__asm__ volatile("csrr %0, mie" : "=r"(mie));
	mie &= ~MIE_MTIE_BIT;
	__asm__ volatile("csrw mie, %0" ::"r"(mie));
}

void timer_set_callback(timer_callback_t cb)
{
	g_callback = cb;
}

void timer_enable_smode_forwarding(void)
{
	g_forward_to_smode = 1;
}

void timer_on_interrupt(void)
{
	timer_arm_next();

	if (g_forward_to_smode) {
		/* No real S-mode timer source exists in the base CLINT, so
		 * we fake one: set the (M-mode-writable) SSIP bit and mret
		 * straight back. Since mideleg delegates SSI to S-mode
		 * (trap_setup_smode(), trap.c) and S-mode has sie.SSIE +
		 * sstatus.SIE enabled (scheduler_start(), task.c), this
		 * immediately re-traps into strap_vector - but this time
		 * with S-mode's own sepc/sstatus, correctly reflecting
		 * whichever task instruction was actually interrupted. */
		__asm__ volatile("csrw sip, %0" ::"r"((uint64_t)SIP_SSIP));
		return;
	}

	if (g_callback)
		g_callback();
}
