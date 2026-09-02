/* kmain.c - kernel entry from boot.S. This grows across milestones: each
 * one's demo runs in order on every boot, ending in a single final
 * "KERNEL DONE" so `make test` can validate every completed milestone
 * against one kernel build. */
#include "uart.h"
#include "trap.h"
#include "timer.h"
#include "pmm.h"
#include "vm.h"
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

/* Milestone 4: build Sv39 page tables, switch to S-mode, then run the
 * paging demo (which must run in S-mode, since that's the mode paging
 * actually applies to) from smain() below. Once we drop to S-mode via
 * enter_smode() we never come back to M-mode, so everything past this
 * point in the boot sequence - including "KERNEL DONE" - lives in
 * smain(), not kmain(). */
#define UART_BASE 0x10000000UL
#define UART_MAP_SIZE 0x1000UL

#define CLINT_BASE 0x02000000UL
#define CLINT_MAP_SIZE 0x10000UL

#define RAM_BASE 0x80000000UL
#define RAM_SIZE (128UL * 1024 * 1024)

#define VM_DEMO_VA    0x40000000UL
#define VM_DEMO_MAGIC 0xDEADBEEFUL
#define VM_FAULT_VA   0x50000000UL

static uint64_t *g_root;

static void smain(void) __attribute__((noreturn));

static void setup_m4_pagetables(void)
{
	g_root = vm_root_create();
	if (!g_root) {
		kprintf("PAGING FAIL\n");
		kprintf("KERNEL DONE\n");
		for (;;)
			__asm__ volatile("wfi");
	}

	vm_identity_map_range(g_root, RAM_BASE, RAM_SIZE,
			       PTE_R | PTE_W | PTE_X);
	vm_identity_map_range(g_root, UART_BASE, UART_MAP_SIZE, PTE_R | PTE_W);
	vm_identity_map_range(g_root, CLINT_BASE, CLINT_MAP_SIZE,
			       PTE_R | PTE_W);

	vm_enable(g_root);
}

/* Forces a plain 4-byte `lw` (no compressed `c.lw` substitution), so the
 * S-mode trap handler can recover deterministically by adding exactly 4
 * to sepc - see trap_handler_s() in trap.c. */
static uint32_t forced_uncompressed_load32(volatile uint32_t *addr)
{
	uint32_t v;
	__asm__ volatile(".option push\n"
			  ".option norvc\n"
			  "lw %0, 0(%1)\n"
			  ".option pop\n"
			  : "=r"(v)
			  : "r"(addr));
	return v;
}

static void demo_m4_paging(void)
{
	void *demo_page = pmm_alloc_page();
	int mapped = demo_page &&
		     vm_map(g_root, VM_DEMO_VA, (uint64_t)demo_page,
			    PTE_R | PTE_W) == 0;

	if (mapped) {
		volatile uint32_t *phys = (volatile uint32_t *)demo_page;
		volatile uint32_t *virt = (volatile uint32_t *)VM_DEMO_VA;

		*phys = (uint32_t)VM_DEMO_MAGIC;
		__asm__ volatile("sfence.vma zero, zero");

		if (*virt == (uint32_t)VM_DEMO_MAGIC)
			kprintf("PAGING OK\n");
		else
			kprintf("PAGING FAIL\n");
	} else {
		kprintf("PAGING FAIL\n");
	}

	/* VM_FAULT_VA is deliberately never mapped: this load must fault,
	 * caught + recovered by trap_handler_s (Milestone 4's protection
	 * check). */
	(void)forced_uncompressed_load32((volatile uint32_t *)VM_FAULT_VA);
}

static void smain(void)
{
	demo_m4_paging();

	kprintf("KERNEL DONE\n");
	for (;;)
		__asm__ volatile("wfi");
}

void kmain(void)
{
	uart_init();
	kprintf("Hello from kernel\n");

	trap_init();
	demo_m2_timer();
	demo_m3_pmm();

	setup_m4_pagetables();
	trap_setup_smode();
	enter_smode(smain);
}
