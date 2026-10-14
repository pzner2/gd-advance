/*
 * hw_access.h - raw 32-bit register access for the TI-Nspire back end.
 *
 * On the calculator the registers are memory mapped; for the PC unit tests
 * (the tests/ programs, -DGD_HW_SIM) they are provided by a simulated device instead, so
 * the timer start-up / validation logic can be exercised without hardware.
 */
#ifndef HW_ACCESS_H
#define HW_ACCESS_H

#include <stdint.h>

#ifdef GD_HW_SIM
uint32_t hw_rd32(uint32_t addr);
void     hw_wr32(uint32_t addr, uint32_t value);
#else
static inline uint32_t hw_rd32(uint32_t addr) { return *(volatile uint32_t *)addr; }
static inline void     hw_wr32(uint32_t addr, uint32_t value) { *(volatile uint32_t *)addr = value; }
#endif

#endif
