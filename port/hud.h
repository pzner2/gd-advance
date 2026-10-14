/*
 * hud.h - frame-rate / frame-time counter (the "show FPS" overlay).
 *
 * hud_frame() is called once per game frame.  It measures over windows of at least one
 * second of the clock it is given (hardware ticks on the calculator, wall seconds as a
 * fallback), so a steady 60 Hz reads exactly 60.
 *   fps       game frames per second (what the game's speed really is)
 *   draw_fps  frames that were actually drawn (the pacer skips drawing when it falls behind)
 *   avg/max   time the game + renderer needed per frame, in 0.1 ms (needs the hardware
 *             timer; 16.7 ms is the budget for 60 fps)
 *   phases    where that time goes: LOGIC (the game's main loop), VBLANK (its per-frame handler),
 *             RENDER (software PPU) and SHOW (stretch + copy to the LCD)
 */
#ifndef HUD_H
#define HUD_H

#include <stdint.h>

typedef struct {
    int      valid;        /* 0 until the first full window has been measured */
    unsigned fps;
    unsigned draw_fps;
    int      has_busy;     /* 1 if avg_ms10 / max_ms10 are real */
    unsigned avg_ms10;
    unsigned max_ms10;
    int      has_phase;    /* 1 if ph_ms10[] is real */
    unsigned ph_ms10[4];   /* average per frame, in 0.1 ms: logic, vblank handler, render, present */
} hud_stats_t;

void hud_reset(void);                                   /* forget the current window (after a pause) */

/* now: monotonically increasing clock, hz: its units per second, busy_ticks: clock units spent
 * outside the frame wait since the previous call (only if has_busy), drawn: this frame was drawn. */
void hud_frame(uint32_t now, uint32_t hz, int has_busy, uint32_t busy_ticks, int drawn);

/* Time one phase of the current frame took (platform.h PH_*), in clock units of hud_frame()'s hz. */
void hud_phase(int phase, uint32_t ticks);

const hud_stats_t *hud_stats(void);

/* Draws the counter (up to four lines) in the top-left corner of a 320x240 frame. */
void hud_draw(uint16_t *buf);

#endif
