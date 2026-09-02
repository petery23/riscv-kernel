/* kmain.c - kernel entry from boot.S. This grows across milestones: each
 * one's demo runs in order on every boot, ending in a single final
 * "KERNEL DONE" so `make test` can validate every completed milestone
 * against one kernel build. */
#include "uart.h"
#include "trap.h"
#include "timer.h"
#include "pmm.h"
#include "vm.h"
#include "task.h"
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

/* Milestone 5: 3 tasks, round-robin preempted by the timer (forwarded
 * M-mode -> S-mode as a supervisor software interrupt; see task.c). */
#define M5_NUM_TASKS   3
#define M5_MIN_PRINTS  5

/* Indexed 1..M5_NUM_TASKS to match the printed task ids. */
static volatile int m5_print_count[M5_NUM_TASKS + 1];

/* "Do a little work": wait for at least one more scheduler tick to have
 * been handled since this loop iteration started. QEMU's virtual clock
 * tracks real elapsed host time, so a fixed busy-loop iteration count
 * can't be reliably tuned against it (it was tried - see PROGRESS.md's
 * Milestone 5 entry); waiting on the tick count instead is exact
 * regardless of host speed, since it only advances via an actual timer
 * interrupt, which by this scheduler's round-robin design always also
 * means this task has been switched away from and back. wfi (rather
 * than a tight spin) also turned out to matter for real-time pacing:
 * QEMU's virtual clock is tied to real host time via a callback that a
 * CPU-bound spin loop was apparently delaying, making ticks take ~3x
 * the intended ~100ms; idling via wfi instead lets it fire promptly. */
static void m5_delay(void)
{
	uint64_t start = scheduler_ticks();
	while (scheduler_ticks() == start)
		__asm__ volatile("wfi");
}

static void m5_task_body(int id)
{
	for (;;) {
		kprintf("task %d\n", id);
		m5_print_count[id]++;

		int all_done = 1;
		for (int i = 1; i <= M5_NUM_TASKS; i++) {
			if (m5_print_count[i] < M5_MIN_PRINTS) {
				all_done = 0;
				break;
			}
		}
		if (all_done)
			scheduler_stop();

		m5_delay();
	}
}

static void m5_task1(void) { m5_task_body(1); }
static void m5_task2(void) { m5_task_body(2); }
static void m5_task3(void) { m5_task_body(3); }

static void demo_m5_tasks(void)
{
	task_create(m5_task1);
	task_create(m5_task2);
	task_create(m5_task3);

	scheduler_start();

	kprintf("SCHED DONE\n");
}

/* Milestone 6: 5 short-lived tasks in their own scheduling session
 * (task_reset_session() - M5's 3 tasks are left exactly as suspended
 * and are not part of this round-robin). Each spawns, yields a couple
 * of times ("do a little work"), and exits; task_exit() frees its
 * stack back to pmm (reclaimed lazily - see task.c - so task_reap()
 * catches anything not yet reclaimed before the free-count check). */
static void m6_task_body(int id)
{
	kprintf("spawned %d\n", id);
	task_yield();
	task_yield();
	kprintf("exiting %d\n", id);
	task_exit();
}

static void m6_task1(void) { m6_task_body(1); }
static void m6_task2(void) { m6_task_body(2); }
static void m6_task3(void) { m6_task_body(3); }
static void m6_task4(void) { m6_task_body(4); }
static void m6_task5(void) { m6_task_body(5); }

static void demo_m6_lifecycle(void)
{
	task_reset_session();

	size_t before = pmm_free_count();
	kprintf("PMM_LIFECYCLE_BEFORE %d\n", (int)before);

	task_create(m6_task1);
	task_create(m6_task2);
	task_create(m6_task3);
	task_create(m6_task4);
	task_create(m6_task5);

	scheduler_start();
	task_reap();

	size_t after = pmm_free_count();
	kprintf("PMM_LIFECYCLE_AFTER %d\n", (int)after);

	if (before == after)
		kprintf("LIFECYCLE OK\n");
}

static void smain(void)
{
	demo_m4_paging();
	demo_m5_tasks();
	demo_m6_lifecycle();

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

	/* M2's demo left the M-mode timer disabled (timer_stop()). M5's
	 * scheduler needs ticks again, but mie is M-mode-only and we
	 * never return to M-mode after enter_smode() below, so this has
	 * to happen here. Clear M2's callback first: until scheduler_start()
	 * (S-mode) turns on S-mode forwarding, any tick that fires in the
	 * meantime must be a no-op, not re-invoke the finished M2 demo
	 * (which would print stray "tick 11" and re-disable the timer). */
	timer_set_callback(0);
	timer_reenable();

	enter_smode(smain);
}
