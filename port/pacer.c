/* pacer.c - see pacer.h */
#include "pacer.h"

#define MAX_FPS_DEN        PACER_TARGET_FPS
#define CAL_WINDOW_SECONDS 8          /* length of the calibration measurement (edge noise <= 1 frame / 8 s = 0.2 %) */
#define CAL_TOLERANCE_PCT  1          /* keep the nominal rate when within +-1 % */

static pacer_ticks_fn   g_ticks;
static pacer_seconds_fn g_seconds;

static uint32_t g_tps;                /* ticks per second in use                        */
static uint64_t g_frame_fx;           /* ticks per frame, 16.16 fixed point             */
static uint64_t g_acc;                /* elapsed ticks since init, extended to 64 bits  */
static uint32_t g_last_raw;
static uint64_t g_deadline_fx;        /* deadline of the current frame, 16.16 ticks     */
static uint32_t g_consec_skips;

static uint32_t g_frames, g_skipped, g_resyncs;
static int      g_recalibrated;

/* calibration state: 0 = idle, 1 = waiting for a second edge, 2 = measuring, 3 = done */
static int      g_cal_state;
static uint32_t g_cal_s0, g_cal_anchor_s;
static uint64_t g_cal_anchor_ticks;

static uint64_t elapsed_ticks(void)
{
    uint32_t raw = g_ticks();
    g_acc += (uint32_t)(raw - g_last_raw);     /* wrap-safe */
    g_last_raw = raw;
    return g_acc;
}

void pacer_init(pacer_ticks_fn ticks, pacer_seconds_fn seconds, uint32_t ticks_per_second)
{
    g_ticks   = ticks;
    g_seconds = seconds;
    g_tps     = ticks_per_second ? ticks_per_second : 32768u;
    g_frame_fx = ((uint64_t)g_tps << 16) / MAX_FPS_DEN;

    g_acc = 0;
    g_last_raw = g_ticks();
    g_deadline_fx = g_frame_fx;               /* first frame is due one frame period from now */
    g_consec_skips = 0;
    g_frames = g_skipped = g_resyncs = 0;
    g_recalibrated = 0;
    g_cal_state = 0;
}

static void calibrate(void)
{
    if (!g_seconds || g_cal_state >= 3) return;

    const uint32_t s = g_seconds();

    if (g_cal_state == 0) {
        g_cal_s0 = s;
        g_cal_state = 1;
    } else if (g_cal_state == 1) {
        if (s != g_cal_s0) {                  /* first second edge: start of the measurement */
            g_cal_anchor_s = s;
            g_cal_anchor_ticks = g_acc;
            g_cal_state = 2;
        }
    } else {                                  /* state 2 */
        const uint32_t ds = (uint32_t)(s - g_cal_anchor_s);
        if (ds >= CAL_WINDOW_SECONDS) {
            const uint64_t dt = g_acc - g_cal_anchor_ticks;
            const uint64_t hz = dt / ds;
            if (hz >= 1000u && hz <= 400000000u) {
                const uint64_t diff = hz > g_tps ? hz - g_tps : (uint64_t)g_tps - hz;
                if (diff * 100u > (uint64_t)g_tps * CAL_TOLERANCE_PCT) {
                    g_tps = (uint32_t)hz;
                    g_frame_fx = (hz << 16) / MAX_FPS_DEN;
                    g_deadline_fx = (g_acc << 16) + g_frame_fx;
                    g_recalibrated = 1;
                }
            }
            g_cal_state = 3;
        }
    }
}

int pacer_wait(void)
{
    uint64_t now_fx;
    for (;;) {
        now_fx = elapsed_ticks() << 16;
        if (now_fx >= g_deadline_fx) break;
    }

    const uint64_t late_fx = now_fx - g_deadline_fx;
    g_deadline_fx += g_frame_fx;

    int skip = 0;
    if (late_fx > 3 * g_frame_fx) {
        /* far behind (OS stall, ...): re-synchronise, do not burst */
        g_deadline_fx = now_fx + g_frame_fx;
        g_consec_skips = 0;
        g_resyncs++;
    } else if (late_fx >= g_frame_fx) {
        if (g_consec_skips < PACER_MAX_SKIP) { skip = 1; g_consec_skips++; g_skipped++; }
        else                                   g_consec_skips = 0;
    } else {
        g_consec_skips = 0;
    }

    g_frames++;
    calibrate();
    return skip;
}

uint32_t pacer_ticks_per_second(void) { return g_tps; }
int      pacer_was_recalibrated(void) { return g_recalibrated; }
uint32_t pacer_frames(void)           { return g_frames; }
uint32_t pacer_skipped_frames(void)   { return g_skipped; }
uint32_t pacer_resyncs(void)          { return g_resyncs; }
