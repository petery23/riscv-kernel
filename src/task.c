/* task.c - kernel tasks and a preemptive round-robin scheduler. Each
 * task gets its own kernel stack (one pmm page) and a saved
 * callee-saved-register context (struct context / swtch(), switch.S).
 * The timer interrupt is forwarded from M-mode into S-mode as a
 * supervisor software interrupt (timer.c, trap.c); trap_handler_s calls
 * scheduler_tick() on every one of those, which is where the actual
 * preemptive task switch happens. task_yield()/task_exit() (Milestone
 * 6) do the same kind of switch voluntarily, from ordinary task code.
 */
#include "task.h"
#include "pmm.h"
#include "timer.h"

#define TASK_STACK_SIZE PMM_PAGE_SIZE

struct task {
	struct context ctx;
	void *stack;
	int used;
};

static struct task tasks[TASK_MAX];
static int num_tasks = 0;
static int run_queue_base = 0; /* first index of the current session */
static int current_task = -1;

/* The context of whatever called scheduler_start() - resumed once the
 * current session has nothing left to run. */
static struct context boot_ctx;

/* swtch()'s "save into" side for task_exit(): a task that is exiting is
 * never resumed, so there is nothing worth saving - this just gives
 * swtch() a harmless place to write. */
static struct context trash_ctx;

static task_fn_t task_entry[TASK_MAX];
static volatile int stop_requested = 0;
static volatile uint64_t tick_count = 0;

/* A task can't free its own stack while it's still running on it. Its
 * exit switches away first and leaves the stack here; the next safe
 * point (scheduler_tick() or task_yield(), running on some *other*
 * task's stack) reclaims it, since by then it's guaranteed unused. */
static void *zombie_stack = 0;

extern void swtch(struct context *old, struct context *new);

static void reap_zombie(void)
{
	if (zombie_stack) {
		pmm_free_page(zombie_stack);
		zombie_stack = 0;
	}
}

void task_reap(void)
{
	reap_zombie();
}

/* task_yield()/task_exit()/scheduler_start() all run as ordinary code
 * with interrupts enabled - unlike scheduler_tick(), which only ever
 * runs from inside a trap, where hardware has already cleared
 * sstatus.SIE. Without this, a real timer tick landing between
 * "current_task = next" and the swtch() that's supposed to make that
 * true would have scheduler_tick() see current_task already pointing
 * at the *target* task and save the (still actually-running) caller's
 * live registers into the target's context slot, clobbering whatever
 * it actually had suspended there. Disabling interrupts around the
 * read-modify-swtch makes the whole thing atomic from
 * scheduler_tick()'s point of view. Callers re-enable on the way back
 * out where they resume normally (task_yield(), scheduler_start()) -
 * a later swtch() back into that exact call is a plain `ret`, not a
 * trap return, so hardware won't restore sstatus.SIE on its own
 * (same reason task_trampoline() needs this for a task's very first
 * run). task_exit() never resumes, so it only ever needs the "off". */
static void interrupts_off(void)
{
	__asm__ volatile("csrci sstatus, 0x2");
}

static void interrupts_on(void)
{
	__asm__ volatile("csrsi sstatus, 0x2");
}

/* Finds the next used task after `from`, searching forward within the
 * current session's range [run_queue_base, num_tasks). Returns -1 if
 * none are runnable (from may be outside that range, e.g.
 * run_queue_base - 1, to mean "start of session"). */
static int next_active(int from)
{
	int n = num_tasks - run_queue_base;
	if (n <= 0)
		return -1;

	for (int i = 1; i <= n; i++) {
		int idx = run_queue_base + ((from - run_queue_base + i) % n);
		if (tasks[idx].used)
			return idx;
	}
	return -1;
}

/* Every task's ctx.ra starts out pointing here. current_task is already
 * set to this task's id by whoever swtch()ed into it (scheduler_start(),
 * scheduler_tick(), task_yield() or task_exit()), so it doubles as
 * "which task am I". */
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

	task_exit(); /* safety net if fn() returns without calling this */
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
	t->stack = stack;
	task_entry[id] = fn;
	t->ctx.ra = (uint64_t)task_trampoline;
	t->ctx.sp = (uint64_t)stack + TASK_STACK_SIZE;

	return id;
}

void task_reset_session(void)
{
	run_queue_base = num_tasks;
	stop_requested = 0;
}

#define SIE_SSIE    (1UL << 1)
#define SSTATUS_SIE (1UL << 1)

void scheduler_start(void)
{
	int first = next_active(run_queue_base - 1);
	if (first < 0)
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

	current_task = first;
	swtch(&boot_ctx, &tasks[first].ctx);
	/* Resumes here once the session has nothing left to run, via
	 * whichever task last swtch()ed back to boot_ctx - not a trap
	 * return, so make sure interrupts are left enabled regardless of
	 * whatever sstatus state that task happened to swtch() away in. */
	interrupts_on();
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
	reap_zombie();

	if (current_task < 0)
		return; /* stray tick before/after scheduling is active */

	int prev = current_task;
	int next = stop_requested ? -1 : next_active(prev);

	current_task = next;
	swtch(&tasks[prev].ctx, next < 0 ? &boot_ctx : &tasks[next].ctx);
}

void task_yield(void)
{
	interrupts_off();
	reap_zombie();

	if (current_task < 0) {
		interrupts_on();
		return;
	}

	int prev = current_task;
	int next = next_active(prev);
	if (next < 0 || next == prev) {
		interrupts_on();
		return; /* nothing else runnable to yield to */
	}

	current_task = next;
	swtch(&tasks[prev].ctx, &tasks[next].ctx);
	interrupts_on(); /* resumed later, via a plain ret - see above */
}

void task_exit(void)
{
	interrupts_off();

	/* Flush whatever the *previous* task_exit() left pending first:
	 * back-to-back exits (as in M6's demo, where every task yields
	 * straight into the next exiting) would otherwise overwrite
	 * zombie_stack before it's ever reclaimed, leaking that stack. */
	reap_zombie();

	int me = current_task;

	tasks[me].used = 0;
	zombie_stack = tasks[me].stack;

	int next = next_active(me);
	current_task = next;
	swtch(&trash_ctx, next < 0 ? &boot_ctx : &tasks[next].ctx);

	__builtin_unreachable();
}
