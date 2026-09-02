/* kmain.c - kernel entry from boot.S. This grows across milestones: each
 * one's demo runs in order on every boot, ending in a single final
 * "KERNEL DONE" so `make test` can validate every completed milestone
 * against one kernel build. */
#include "uart.h"

void kmain(void)
{
	uart_init();
	kprintf("Hello from kernel\n");

	kprintf("KERNEL DONE\n");
	for (;;)
		__asm__ volatile("wfi");
}
