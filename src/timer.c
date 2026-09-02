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

static void timer_arm_next(void)
{
	CLINT_MTIMECMP = CLINT_MTIME + TICK_INTERVAL;
}

void timer_init(timer_callback_t cb)
{
	uint64_t mie, mstatus;

	g_callback = cb;
	timer_arm_next();

	__asm__ volatile("csrr %0, mie" : "=r"(mie));
	mie |= MIE_MTIE_BIT;
	__asm__ volatile("csrw mie, %0" ::"r"(mie));

	__asm__ volatile("csrr %0, mstatus" : "=r"(mstatus));
	mstatus |= MSTATUS_MIE_BIT;
	__asm__ volatile("csrw mstatus, %0" ::"r"(mstatus));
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

void timer_on_interrupt(void)
{
	timer_arm_next();
	if (g_callback)
		g_callback();
}
