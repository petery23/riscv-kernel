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

/* Swaps the interrupt callback without touching interrupt enable state. */
void timer_set_callback(timer_callback_t cb);

/* Called from trap.c on every machine timer interrupt: reprograms the
 * next deadline, then invokes the registered callback. */
void timer_on_interrupt(void);

#endif
