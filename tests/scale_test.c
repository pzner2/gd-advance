/* scale_test.c - checks scale_frame_to_full() against the plain per-pixel formula.
 *   gcc -O2 -Iport -o /tmp/scale_test tests/scale_test.c port/scale.c && /tmp/scale_test */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "scale.h"
#include "render.h"

static uint16_t src[LCD_W * LCD_H] __attribute__((aligned(32)));
static uint16_t dst[LCD_W * LCD_H] __attribute__((aligned(32)));

int main(void)
{
    /* garbage in the border, a unique value (x*7+y*13 mod 65521) per picture pixel */
    memset(src, 0xAB, sizeof src);
    for (int y = 0; y < VIEW_H; y++)
        for (int x = 0; x < VIEW_W; x++)
            src[(VIEW_Y0 + y) * LCD_W + VIEW_X0 + x] = (uint16_t)((x * 7 + y * 13) % 65521);
    memset(dst, 0x55, sizeof dst);

    scale_frame_to_full(src, dst);

    int bad = 0;
    for (int j = 0; j < LCD_H; j++) {
        const int sy = (2 * j + 1) / 3;                       /* centred nearest neighbour */
        for (int i = 0; i < LCD_W; i++) {
            const int sx = ((2 * i + 1) * 3) / 8;
            const uint16_t want = src[(VIEW_Y0 + sy) * LCD_W + VIEW_X0 + sx];
            if (dst[j * LCD_W + i] != want) {
                if (bad < 5) printf("mismatch at dst(%d,%d): got %04x want %04x\n", i, j, dst[j * LCD_W + i], want);
                bad++;
            }
        }
    }
    /* the corners of the picture must land exactly on the corners of the screen */
    const int corners = dst[0] == src[VIEW_Y0 * LCD_W + VIEW_X0] &&
                        dst[LCD_W - 1] == src[VIEW_Y0 * LCD_W + VIEW_X0 + VIEW_W - 1] &&
                        dst[(LCD_H - 1) * LCD_W] == src[(VIEW_Y0 + VIEW_H - 1) * LCD_W + VIEW_X0] &&
                        dst[LCD_H * LCD_W - 1] == src[(VIEW_Y0 + VIEW_H - 1) * LCD_W + VIEW_X0 + VIEW_W - 1];
    printf("scale_test: %d mismatches, corners %s\n", bad, corners ? "ok" : "WRONG");
    return (bad || !corners) ? 1 : 0;
}
