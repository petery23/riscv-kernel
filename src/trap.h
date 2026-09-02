/* trap.h - trap vector installation and the M-mode -> S-mode switch. */
#ifndef TRAP_H
#define TRAP_H

/* Installs mtvec (mtrap_vector). */
void trap_init(void);

/* Installs stvec (strap_vector) and delegates page-fault exceptions
 * (instruction/load/store) to S-mode via medeleg, so they trap straight
 * to strap_vector instead of mtrap_vector. */
void trap_setup_smode(void);

/* Sets mstatus.MPP=S, mepc=entry, and mret's into S-mode at entry.
 * Never returns to the caller. */
void enter_smode(void (*entry)(void)) __attribute__((noreturn));

#endif
