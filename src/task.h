/* task.h - kernel tasks and a preemptive round-robin scheduler. */
#ifndef TASK_H
#define TASK_H

#include <stdint.h>

#define TASK_MAX 8 /* M5 uses 3 (never exit), M6 adds up to 5 more */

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

/* Starts a new scheduling session: only tasks created after this call
 * are considered for round-robin (earlier ones, e.g. M5's 3 tasks that
 * run forever, are left exactly as suspended and never resumed).
 * Milestone 5 never needs this (there's only ever one session); it
 * exists for Milestone 6, which runs a second, independent batch of
 * short-lived tasks after M5's. */
void task_reset_session(void);

/* swtch()es into the first task of the current session - enabling
 * sie.SSIE + sstatus.SIE and telling timer.c to forward ticks to
 * S-mode first. Returns once every task in the session has stopped
 * running: either scheduler_stop() was called (M5) and the next tick
 * switches back here, or the last task exited (M6) and had nothing
 * left to hand off to. */
void scheduler_start(void);

/* Called from trap_handler_s (trap.c) on every forwarded timer tick:
 * swtch()es to the next runnable task round-robin, or back to
 * scheduler_start()'s caller if the session has nothing left to run. */
void scheduler_tick(void);

/* Requests that the next scheduler_tick() return to scheduler_start()'s
 * caller instead of switching to another task (Milestone 5's stopping
 * condition; Milestone 6 stops naturally once every task has exited). */
void scheduler_stop(void);

/* Number of ticks handled so far. QEMU's virtual clock (and so the
 * ~100ms period between ticks) tracks real elapsed host time, which
 * varies with host load - so tasks that want to pace themselves in a
 * host-speed-independent way should wait for this to change rather
 * than spinning a fixed iteration count. */
uint64_t scheduler_ticks(void);

/* Milestone 6: voluntarily switches to the next runnable task in the
 * current session without waiting for a tick. A no-op if there is no
 * other runnable task to switch to. */
void task_yield(void);

/* Milestone 6: removes the calling task from the run queue, frees its
 * kernel stack back to pmm (once it's safe to - see task.c), and
 * switches to the next runnable task, or back to scheduler_start()'s
 * caller if none remain. Never returns. Also called automatically by
 * the task trampoline if a task function returns without calling this
 * itself. */
void task_exit(void) __attribute__((noreturn));

/* Frees any task stack that task_exit() has finished with but hadn't
 * yet had a safe opportunity to reclaim (normally done lazily, from
 * inside scheduler_tick()/task_yield()). Callers that need pmm's free
 * count to be fully up to date right after a session ends - Milestone
 * 6's demo - should call this once first. */
void task_reap(void);

#endif
