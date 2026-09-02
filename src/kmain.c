/* kmain.c - kernel entry from boot.S. This grows across milestones: each
 * one's demo runs in order on every boot, ending in a single final
 * "KERNEL DONE" so `make test` can validate every completed milestone
 * against one kernel build. */
#include "uart.h"
#include "trap.h"
#include "timer.h"

#define M2_TICK_TARGET 10

static volatile int m2_tick_count = 0;

static void m2_tick_callback(void)
{
	m2_tick_count++;
	kprintf("tick %d\n", m2_tick_count);
	if (m2_tick_count >= M2_TICK_TARGET)
		timer_stop();
}

static void demo_m2_timer(void)
{
	timer_init(m2_tick_callback);
	while (m2_tick_count < M2_TICK_TARGET)
		__asm__ volatile("wfi");
}

void kmain(void)
{
	uart_init();
	kprintf("Hello from kernel\n");

	trap_init();
	demo_m2_timer();

	kprintf("KERNEL DONE\n");
	for (;;)
		__asm__ volatile("wfi");
}
