/* nspire_timer.c - see nspire_timer.h */
#include "nspire_timer.h"
#include "hw_access.h"

#define TIMER1_BASE  0x900C0000u
#define TIMER2_BASE  0x900D0000u

#define TMR_LOAD     0x00u
#define TMR_VALUE    0x04u
#define TMR_CTRL     0x08u
#define TMR_SPEED    0x80u

/* control register: bit7 enable, bit6 periodic, bit5 interrupt enable, bit1 32-bit */
#define CTRL_FREE_RUNNING_32BIT  0x82u

#define NOMINAL_HZ   32768u

static struct {
    uint32_t base;
    uint32_t saved_load, saved_ctrl, saved_speed;
    int      speed_touched;
    int      which;                     /* 0 none, 1, 2 */
} tm;

/* The counter must tick, only ever go down by small steps, and not be stuck. */
static int validate(uint32_t base)
{
    uint32_t first = hw_rd32(base + TMR_VALUE);
    uint32_t prev  = first;
    int changes = 0;

    for (int i = 0; i < 400000 && changes < 64; i++) {
        const uint32_t v = hw_rd32(base + TMR_VALUE);
        if (v != prev) {
            if ((uint32_t)(prev - v) > 0x10000u) return 0;   /* went up / jumped: not a clean down counter */
            prev = v;
            changes++;
        }
    }
    return changes >= 8 && (uint32_t)(first - prev) < 0x00100000u;
}

static int try_timer(uint32_t base, int which, int set_speed)
{
    tm.base        = base;
    tm.which       = which;
    tm.saved_load  = hw_rd32(base + TMR_LOAD);
    tm.saved_ctrl  = hw_rd32(base + TMR_CTRL);
    tm.saved_speed = hw_rd32(base + TMR_SPEED);
    tm.speed_touched = 0;

    hw_wr32(base + TMR_CTRL, 0);                       /* stop it                                  */
    if (set_speed) {                                   /* first timer: select the 32 kHz clock      */
        hw_wr32(base + TMR_SPEED, 0xAu);
        tm.speed_touched = 1;
    }
    hw_wr32(base + TMR_LOAD, 0xFFFFFFFFu);             /* also reloads the counter                  */
    hw_wr32(base + TMR_CTRL, CTRL_FREE_RUNNING_32BIT); /* run, free running, interrupts masked      */

    if (validate(base)) return 1;

    nspire_timer_stop();                               /* undo everything, caller tries the next one */
    return 0;
}

int nspire_timer_start(void)
{
    if (tm.which) return 1;
#if !defined(GD_TIMER_FORCE) || GD_TIMER_FORCE == 1
    if (try_timer(TIMER1_BASE, 1, 1)) return 1;
#endif
#if !defined(GD_TIMER_FORCE) || GD_TIMER_FORCE == 2
    if (try_timer(TIMER2_BASE, 2, 0)) return 1;
#endif
    return 0;
}

void nspire_timer_stop(void)
{
    if (!tm.which) return;
    hw_wr32(tm.base + TMR_CTRL, 0);
    if (tm.speed_touched) hw_wr32(tm.base + TMR_SPEED, tm.saved_speed);
    hw_wr32(tm.base + TMR_LOAD, tm.saved_load);
    hw_wr32(tm.base + TMR_CTRL, tm.saved_ctrl);
    tm.which = 0;
}

uint32_t nspire_timer_ticks(void)
{
    return ~hw_rd32(tm.base + TMR_VALUE);              /* down counter -> up counter */
}

uint32_t nspire_timer_nominal_hz(void) { return NOMINAL_HZ; }
int      nspire_timer_in_use(void)     { return tm.which; }
