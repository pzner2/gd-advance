/*
 * nspire_timer.h - high-resolution tick source for the TI-Nspire CX II.
 *
 * Uses one of the SP804-style hardware timers (32 kHz, 32-bit, free running,
 * interrupts masked). Start-up is defensive: every candidate timer is
 * programmed, then VALIDATED (must count down cleanly) before it is used, and the
 * registers it touched are restored when the game exits.
 */
#ifndef NSPIRE_TIMER_H
#define NSPIRE_TIMER_H

#include <stdint.h>

/* Build-time override:  -DGD_TIMER_FORCE=0  no hardware timer (soft pacing only)
 *                       -DGD_TIMER_FORCE=1  first timer  (0x900C0000) only
 *                       -DGD_TIMER_FORCE=2  second timer (0x900D0000) only
 * default: try the first timer, then the second.                              */

/* Returns 1 and selects a validated timer, or 0 if none could be validated. */
int      nspire_timer_start(void);
void     nspire_timer_stop(void);              /* restores the registers */
uint32_t nspire_timer_ticks(void);             /* free-running, counts UP */
uint32_t nspire_timer_nominal_hz(void);        /* assumed tick rate (pacer re-calibrates it) */
int      nspire_timer_in_use(void);            /* 0 = none, 1 = first, 2 = second */

#endif
