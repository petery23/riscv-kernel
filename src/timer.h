/* timer.h - CLINT machine-timer (mtimecmp) driver. Fires roughly every
 * 100ms and invokes whatever callback is currently registered: the M2
 * tick-counter demo, and later (M5) the round-robin scheduler. */
#ifndef TIMER_H
#define TIMER_H

typedef void (*timer_callback_t)(void);

/* Registers cb, arms the first deadline, and enables machine timer
 * interrupts (mie.MTIE + mstatus.MIE). */
void timer_init(timer_callback_t cb);

/* Disables machine timer interrupts (mie.MTIE). */
void timer_stop(void);

/* Re-arms the next deadline and re-enables machine timer interrupts
 * without touching the registered callback. Needed because mie is
 * M-mode-only: once the kernel drops to S-mode (Milestone 4) for good,
 * nothing can call this again, so anything that wants ticks after a
 * timer_stop() (Milestone 5's scheduler, following M2's demo) has to
 * do it from M-mode before that switch - see kmain.c's kmain(). */
void timer_reenable(void);

/* Swaps the interrupt callback without touching interrupt enable state. */
void timer_set_callback(timer_callback_t cb);

/* From here on, timer_on_interrupt() stops calling the registered
 * callback and instead forwards each tick to S-mode as a supervisor
 * software interrupt (Milestone 5's scheduler runs entirely in
 * S-mode). */
void timer_enable_smode_forwarding(void);

/* Called from trap.c on every machine timer interrupt: reprograms the
 * next deadline, then invokes the registered callback. */
void timer_on_interrupt(void);

#endif
