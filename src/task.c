/* task.c - kernel tasks and a preemptive round-robin scheduler. Each
 * task gets its own kernel stack (one pmm page) and a saved
 * callee-saved-register context (struct context / swtch(), switch.S).
 * The timer interrupt is forwarded from M-mode into S-mode as a
 * supervisor software interrupt (timer.c, trap.c); trap_handler_s calls
 * scheduler_tick() on every one of those, which is where the actual
 * task switch happens. */
#include "task.h"
#include "pmm.h"
#include "timer.h"

#define TASK_STACK_SIZE PMM_PAGE_SIZE

struct task {
	struct context ctx;
	int used;
};

static struct task tasks[TASK_MAX];
static int num_tasks = 0;
static int current_task = -1;

/* The context of whatever called scheduler_start() - resumed once the
 * demo's stopping condition is reached. */
static struct context boot_ctx;

static task_fn_t task_entry[TASK_MAX];
static volatile int stop_requested = 0;
static volatile uint64_t tick_count = 0;

extern void swtch(struct context *old, struct context *new);

/* Every task's ctx.ra starts out pointing here. current_task is already
 * set to this task's id by whoever swtch()ed into it (scheduler_start()
 * or scheduler_tick()), so it doubles as "which task am I". */
static void task_trampoline(void)
{
	/* A task starts life via a plain `ret` at the end of swtch(), not
	 * `sret` off a trap - so unlike a task resuming after being
	 * preempted, sstatus.SIE was never restored by hardware here. It
	 * was left cleared by whichever trap handler was running when
	 * this task got its first swtch() (scheduler_start()'s call, or a
	 * scheduler_tick() from inside strap_vector); without this, a
	 * freshly-started task would run with interrupts permanently off
	 * and could never be preempted again. */
	__asm__ volatile("csrsi sstatus, 0x2");

	task_fn_t fn = task_entry[current_task];
	fn();
	for (;;)
		__asm__ volatile("wfi"); /* M5 tasks never return */
}

int task_create(task_fn_t fn)
{
	if (num_tasks >= TASK_MAX)
		return -1;

	void *stack = pmm_alloc_page();
	if (!stack)
		return -1;

	int id = num_tasks++;
	struct task *t = &tasks[id];

	t->used = 1;
	task_entry[id] = fn;
	t->ctx.ra = (uint64_t)task_trampoline;
	t->ctx.sp = (uint64_t)stack + TASK_STACK_SIZE;

	return id;
}

#define SIE_SSIE     (1UL << 1)
#define SSTATUS_SIE  (1UL << 1)

void scheduler_start(void)
{
	if (num_tasks == 0)
		return;

	timer_enable_smode_forwarding();

	uint64_t sie;
	__asm__ volatile("csrr %0, sie" : "=r"(sie));
	sie |= SIE_SSIE;
	__asm__ volatile("csrw sie, %0" ::"r"(sie));

	uint64_t sstatus;
	__asm__ volatile("csrr %0, sstatus" : "=r"(sstatus));
	sstatus |= SSTATUS_SIE;
	__asm__ volatile("csrw sstatus, %0" ::"r"(sstatus));

	current_task = 0;
	swtch(&boot_ctx, &tasks[0].ctx);
	/* resumes here once scheduler_tick() switches back to boot_ctx */
}

void scheduler_stop(void)
{
	stop_requested = 1;
}

uint64_t scheduler_ticks(void)
{
	return tick_count;
}

void scheduler_tick(void)
{
	tick_count++;

	if (current_task < 0)
		return; /* stray tick before/after scheduling is active */

	int prev = current_task;

	if (stop_requested) {
		current_task = -1;
		swtch(&tasks[prev].ctx, &boot_ctx);
		return;
	}

	current_task = (prev + 1) % num_tasks;
	swtch(&tasks[prev].ctx, &tasks[current_task].ctx);
}
