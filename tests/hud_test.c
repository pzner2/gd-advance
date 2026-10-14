/* hud_test.c:  gcc -O2 -Iport -o /tmp/hud_test tests/hud_test.c port/hud.c port/overlay.c && /tmp/hud_test */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "hud.h"
#include "overlay.h"
#include "render.h"

static uint16_t buf[LCD_W * LCD_H];
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void run(int frames_n, double fps, uint32_t busy, int drawn_every)
{
    const uint32_t hz = 32768;
    hud_reset();
    for (int i = 0; i < frames_n; i++)
        hud_frame((uint32_t)(i * (hz / fps) + 0.5), hz, 1, busy, drawn_every ? (i % drawn_every) != 0 || drawn_every == 0 : 1);
}

int main(void)
{
    /* steady 60 Hz, 300 ticks (9.2 ms) of work per frame */
    run(200, 60.0, 300, 0);
    CHECK(hud_stats()->valid, "valid");
    CHECK(hud_stats()->fps == 60, "fps %u", hud_stats()->fps);
    CHECK(hud_stats()->draw_fps == 60, "draw %u", hud_stats()->draw_fps);
    CHECK(hud_stats()->avg_ms10 == 92 && hud_stats()->max_ms10 == 92, "ms10 %u/%u", hud_stats()->avg_ms10, hud_stats()->max_ms10);

    /* a slow level: 45 fps game speed */
    run(200, 45.0, 700, 0);
    CHECK(hud_stats()->fps == 45, "fps %u", hud_stats()->fps);

    /* every 3rd frame not drawn */
    run(240, 60.0, 300, 3);
    CHECK(hud_stats()->fps == 60 && hud_stats()->draw_fps == 40, "fps %u draw %u", hud_stats()->fps, hud_stats()->draw_fps);

    /* not valid before a full second, and valid without busy data when has_busy = 0 */
    hud_reset(); for (int i = 0; i < 30; i++) hud_frame(i * 546u, 32768, 1, 300, 1);
    CHECK(!hud_stats()->valid, "valid too early");
    hud_reset(); for (int i = 0; i < 130; i++) hud_frame(i * 1u, 1, 0, 0, 1);   /* wall-clock fallback: 1 frame per second */
    CHECK(hud_stats()->valid && hud_stats()->fps == 1 && !hud_stats()->has_busy, "soft clock: fps %u", hud_stats()->fps);

    /* per-phase averages: logic 100, vblank 50, render 200, present 150 ticks (3.1 / 1.5 / 6.1 / 4.6 ms x10 = 30,15,61,46) */
    hud_reset();
    for (int i = 0; i < 130; i++) {
        hud_phase(0, 100); hud_phase(1, 50); hud_phase(2, 200); hud_phase(3, 150);
        hud_frame((uint32_t)(i * 546.13 + 0.5), 32768, 1, 500, 1);
    }
    CHECK(hud_stats()->has_phase && hud_stats()->ph_ms10[0] == 31 && hud_stats()->ph_ms10[1] == 15 &&
          hud_stats()->ph_ms10[2] == 61 && hud_stats()->ph_ms10[3] == 46,
          "phases %u %u %u %u", hud_stats()->ph_ms10[0], hud_stats()->ph_ms10[1], hud_stats()->ph_ms10[2], hud_stats()->ph_ms10[3]);

    /* the text renderer: show what it draws */
    memset(buf, 0, sizeof buf);
    overlay_text(buf, 2, 2, "FPS 60 ms", 1, -1, 1);
    for (int y = 2; y < 9; y++) { for (int x = 2; x < 2 + 9 * 6 - 1; x++) putchar(buf[y * LCD_W + x] ? '#' : '.'); putchar('\n'); }

    /* background box and clipping must stay inside the frame */
    memset(buf, 0, sizeof buf);
    overlay_text(buf, 300, 235, "CLIP", 0xFFFF, 0x1111, 2);
    overlay_text(buf, -20, -5, "CLIP", 0xFFFF, 0x1111, 2);
    hud_reset();
    run(130, 60.0, 300, 0);
    hud_draw(buf);

    printf("hud_test: %d problems\n", bad);
    return bad != 0;
}
