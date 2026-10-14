/* hud.c - see hud.h */
#include <stdio.h>
#include "hud.h"
#include "overlay.h"

static hud_stats_t st;
static int      started;
static uint32_t t0;
static uint32_t frames, drawn_frames, busy_sum, busy_max;
static int      busy_ok;
static uint32_t ph_sum[4], ph_cnt[4];

void hud_reset(void)
{
    started = 0;
    frames = drawn_frames = busy_sum = busy_max = 0;
    busy_ok = 1;
    for (int i = 0; i < 4; i++) ph_sum[i] = ph_cnt[i] = 0;
    st.valid = 0;
}

void hud_phase(int phase, uint32_t ticks)
{
    if (phase < 0 || phase > 3) return;
    ph_sum[phase] += ticks;
    ph_cnt[phase]++;
}

static unsigned to_ms10(uint32_t ticks, uint32_t hz)
{
    if (ticks > 400000u) ticks = 400000u;                 /* keep ticks*10000 inside 32 bits */
    return (unsigned)((ticks * 10000u + hz / 2u) / hz);
}

void hud_frame(uint32_t now, uint32_t hz, int has_busy, uint32_t busy_ticks, int drawn)
{
    if (hz == 0) return;
    if (!started) { started = 1; t0 = now; frames = drawn_frames = busy_sum = busy_max = 0; busy_ok = 1; }

    const uint32_t elapsed = now - t0;
    if (elapsed >= hz && frames > 0) {                    /* a window is complete: publish it */
        st.valid    = 1;
        st.fps      = (frames * hz + elapsed / 2u) / elapsed;
        st.draw_fps = (drawn_frames * hz + elapsed / 2u) / elapsed;
        st.has_busy = busy_ok;
        st.avg_ms10 = busy_ok ? to_ms10(busy_sum / frames, hz) : 0;
        st.max_ms10 = busy_ok ? to_ms10(busy_max, hz) : 0;
        st.has_phase = 0;
        for (int i = 0; i < 4; i++) {
            st.ph_ms10[i] = ph_cnt[i] ? to_ms10(ph_sum[i] / ph_cnt[i], hz) : 0;
            if (ph_cnt[i]) st.has_phase = 1;
            ph_sum[i] = ph_cnt[i] = 0;
        }
        t0 = now;
        frames = drawn_frames = busy_sum = busy_max = 0;
        busy_ok = 1;
    }

    frames++;
    if (drawn) drawn_frames++;
    if (has_busy) {
        busy_sum += busy_ticks;
        if (busy_ticks > busy_max) busy_max = busy_ticks;
    } else {
        busy_ok = 0;
    }
}

const hud_stats_t *hud_stats(void) { return &st; }

void hud_draw(uint16_t *buf)
{
    char l1[64], l2[64], l3[64], l4[64];

    if (!st.valid) {
        snprintf(l1, sizeof l1, "FPS --");
        l2[0] = l3[0] = l4[0] = 0;
    } else {
        l3[0] = l4[0] = 0;
        snprintf(l1, sizeof l1, "FPS %u  DRAW %u", st.fps, st.draw_fps);
        if (st.has_busy)
            snprintf(l2, sizeof l2, "FRAME %u.%u MS  MAX %u.%u", st.avg_ms10 / 10u, st.avg_ms10 % 10u,
                     st.max_ms10 / 10u, st.max_ms10 % 10u);
        else
            snprintf(l2, sizeof l2, "FRAME -- MS");
        if (st.has_phase) {
            snprintf(l3, sizeof l3, "LOGIC %u.%u  VBLANK %u.%u MS", st.ph_ms10[0] / 10u, st.ph_ms10[0] % 10u,
                     st.ph_ms10[1] / 10u, st.ph_ms10[1] % 10u);
            snprintf(l4, sizeof l4, "RENDER %u.%u  SHOW %u.%u MS", st.ph_ms10[2] / 10u, st.ph_ms10[2] % 10u,
                     st.ph_ms10[3] / 10u, st.ph_ms10[3] % 10u);
        }
    }
    overlay_text(buf, 3, 3, l1, 0xFFFF, 0x0000, 1);
    if (l2[0]) overlay_text(buf, 3, 13, l2, 0xFFE0, 0x0000, 1);
    if (l3[0]) overlay_text(buf, 3, 23, l3, 0x07FF, 0x0000, 1);
    if (l4[0]) overlay_text(buf, 3, 33, l4, 0x07FF, 0x0000, 1);
}
