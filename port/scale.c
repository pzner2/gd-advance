/* scale.c - see scale.h.  Plain C, endianness: little-endian (ARM926EJ-S and x86). */
#include <string.h>
#include "scale.h"
#include "render.h"

int scale_full_screen = 1;

void scale_frame_to_full(const uint16_t *src, uint16_t *dst)
{
    const uint16_t *win = src + VIEW_Y0 * LCD_W + VIEW_X0;   /* top-left of the 240x160 picture */

    /* 80 blocks: 2 source rows -> 3 destination rows */
    for (int blk = 0; blk < VIEW_H / 2; blk++) {
        const uint16_t *s0 = win + (blk * 2) * LCD_W;        /* source row 2k   -> dest row 3k   */
        const uint16_t *s1 = s0 + LCD_W;                     /* source row 2k+1 -> dest rows 3k+1, 3k+2 */
        uint16_t *d0 = dst + (blk * 3) * LCD_W;
        uint16_t *d1 = d0 + LCD_W;
        uint16_t *d2 = d1 + LCD_W;

        uint32_t *w0 = (uint32_t *)d0;
        uint32_t *w1 = (uint32_t *)d1;
        const uint16_t *p0 = s0;
        const uint16_t *p1 = s1;

        /* 80 groups: 3 source pixels (a,b,c) -> 4 destination pixels (a,b,b,c) = two 32-bit words */
        for (int g = 0; g < VIEW_W / 3; g++) {
            const uint32_t a0 = p0[0], b0 = p0[1], c0 = p0[2];
            const uint32_t a1 = p1[0], b1 = p1[1], c1 = p1[2];
            w0[0] = a0 | (b0 << 16);
            w0[1] = b0 | (c0 << 16);
            w1[0] = a1 | (b1 << 16);
            w1[1] = b1 | (c1 << 16);
            p0 += 3; p1 += 3; w0 += 2; w1 += 2;
        }
        memcpy(d2, d1, LCD_W * sizeof(uint16_t));            /* the doubled row */
    }
}
