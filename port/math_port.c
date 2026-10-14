/*
 * math_port.c - C versions of the two hand-written ARM routines of the GBA
 * project (src/math.s).  Same integer maths, bit for bit.
 */
#include "shim/tonc.h"

extern u16 port_blend_clr(u32 x, u32 y, u32 w);   /* shim/tonc_shim.c */

/* r0 = value, r1 = 2 or 4 -> value >> 1 or value >> 2 (anything else: unchanged) */
s32 step_divide(s32 value, s32 steps)
{
    if (steps == 2) value >>= 1;
    if (steps == 4) value >>= 2;
    return value;
}

/* blend two BGR555 colours: a + (b - a) * alpha / 32 for all three channels */
COLOR blend_clr(const COLOR clra, const COLOR clrb, u32 alpha)
{
    return port_blend_clr(clra, clrb, alpha);
}
