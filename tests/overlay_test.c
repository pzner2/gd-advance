/* overlay_test.c:  gcc -O2 -Iport -o /tmp/overlay_test tests/overlay_test.c port/overlay.c && /tmp/overlay_test */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "overlay.h"
#include "render.h"

static uint16_t buf[LCD_W * LCD_H];

int main(void)
{
    int bad = 0;
    memset(buf, 0, sizeof buf);

    overlay_quit_bar(buf, 12, 24);                                  /* half way */
    for (int x = 0; x < LCD_W; x++) {
        const uint16_t want = (x < LCD_W / 2) ? 0xF800 : 0x2104;
        for (int y = LCD_H - 8; y < LCD_H; y++) if (buf[y * LCD_W + x] != want) bad++;
    }
    for (int y = 0; y < LCD_H - 8; y++)                              /* nothing above the bar */
        for (int x = 0; x < LCD_W; x++) if (buf[y * LCD_W + x] != 0) bad++;

    overlay_quit_bar(buf, 99, 24);                                  /* clamps to full */
    for (int x = 0; x < LCD_W; x++) if (buf[(LCD_H - 1) * LCD_W + x] != 0xF800) bad++;

    memset(buf, 0, sizeof buf);                                     /* clipping must not write outside */
    overlay_fill_rect(buf, -10, -10, 20, 20, 0x1234);
    overlay_fill_rect(buf, LCD_W - 5, LCD_H - 5, 50, 50, 0x1234);
    int painted = 0; for (int i = 0; i < LCD_W * LCD_H; i++) painted += buf[i] == 0x1234;
    if (painted != 10 * 10 + 5 * 5) bad++;

    printf("overlay_test: %d problems\n", bad);
    return bad != 0;
}
