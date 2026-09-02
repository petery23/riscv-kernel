/* kmain.c - kernel entry from boot.S. This grows across milestones: each
 * one's demo runs in order on every boot, ending in a single final
 * "KERNEL DONE" so `make test` can validate every completed milestone
 * against one kernel build. */
#include "uart.h"
#include "trap.h"
#include "timer.h"
#include "pmm.h"
#include <stdint.h>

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

#define M3_ALLOC_COUNT 100
/* Upper bound on pages ever free at once: the locked-in 128MB RAM_SIZE /
 * 4KiB pages (matches pmm.c). Sized so "allocate until NULL" has room to
 * remember every address it hands out, so they can all be freed again
 * afterward and leave the pool intact for later milestones. */
#define M3_MAX_POSSIBLE_PAGES (128UL * 1024 * 1024 / PMM_PAGE_SIZE)

static void *m3_drain_buf[M3_MAX_POSSIBLE_PAGES];

static int page_misaligned(void *p)
{
	return ((uintptr_t)p & (PMM_PAGE_SIZE - 1)) != 0;
}

static void demo_m3_pmm(void)
{
	pmm_init();

	size_t a = pmm_free_count();
	kprintf("PMM_A %d\n", (int)a);

	void *hundred[M3_ALLOC_COUNT];
	for (int i = 0; i < M3_ALLOC_COUNT; i++) {
		hundred[i] = pmm_alloc_page();
		if (hundred[i] == 0 || page_misaligned(hundred[i]))
			kprintf("PMM ERROR\n");
	}

	size_t b = pmm_free_count();
	kprintf("PMM_B %d\n", (int)b);

	for (int i = 0; i < M3_ALLOC_COUNT; i++)
		pmm_free_page(hundred[i]);

	size_t c = pmm_free_count();
	kprintf("PMM_C %d\n", (int)c);

	int drained = 0;
	for (;;) {
		void *p = pmm_alloc_page();
		if (p == 0)
			break;
		if (page_misaligned(p))
			kprintf("PMM ERROR\n");
		m3_drain_buf[drained++] = p;
	}
	kprintf("PMM_D %d\n", drained);

	for (int i = 0; i < drained; i++)
		pmm_free_page(m3_drain_buf[i]);
}

void kmain(void)
{
	uart_init();
	kprintf("Hello from kernel\n");

	trap_init();
	demo_m2_timer();
	demo_m3_pmm();

	kprintf("KERNEL DONE\n");
	for (;;)
		__asm__ volatile("wfi");
}
