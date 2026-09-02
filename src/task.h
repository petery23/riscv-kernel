/* task.h - kernel tasks and a preemptive round-robin scheduler. */
#ifndef TASK_H
#define TASK_H

#include <stdint.h>

#define TASK_MAX 8 /* M5 uses 3, M6 adds up to 5 more, one at a time */

typedef void (*task_fn_t)(void);

/* Callee-saved context saved/restored by swtch() (switch.S): ra, sp,
 * and s0-s11. Field order must match switch.S's offsets exactly. */
struct context {
	uint64_t ra;
	uint64_t sp;
	uint64_t s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
};

/* Creates a new task with its own pmm-allocated kernel stack, ready to
 * run fn once scheduled. Returns its task id (>=0), or -1 if pmm is out
 * of pages or the task table is full. */
int task_create(task_fn_t fn);

/* Delegates the first task table slot to "current", then swtch()es into
 * it - enabling sie.SSIE + sstatus.SIE and telling timer.c to forward
 * ticks to S-mode first. Returns once scheduler_stop() has been
 * requested and the next tick switches back here. */
void scheduler_start(void);

/* Called from trap_handler_s (trap.c) on every forwarded timer tick:
 * swtch()es to the next task round-robin, or - once scheduler_stop()
 * was requested - back to scheduler_start()'s caller. */
void scheduler_tick(void);

/* Requests that the next scheduler_tick() return to scheduler_start()'s
 * caller instead of switching to another task. */
void scheduler_stop(void);

/* Number of ticks handled so far. QEMU's virtual clock (and so the
 * ~100ms period between ticks) tracks real elapsed host time, which
 * varies with host load - so tasks that want to pace themselves in a
 * host-speed-independent way should wait for this to change rather
 * than spinning a fixed iteration count. */
uint64_t scheduler_ticks(void);

#endif
