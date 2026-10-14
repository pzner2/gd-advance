/*
 * pacer_test.c - simulates the Nspire frame loop on a fake 32 kHz counter and checks
 * that the pacer really delivers 60 frames per second under realistic conditions.
 *
 *   fake clock : every read of the counter advances time by 1 tick (~30 us, like a
 *                bus read plus a little), "work" advances it explicitly.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include "../port/pacer.h"

static uint64_t g_now;            /* fake time in true ticks of 1/32768 s */
static uint32_t g_wrap_offset;    /* start offset to exercise the 32-bit wrap */
static double   g_rate = 1.0;     /* real counter rate relative to nominal (calibration test) */

static uint32_t fake_ticks(void)
{
    g_now += 1;
    return (uint32_t)((uint64_t)(g_now * g_rate) + g_wrap_offset);
}
static uint32_t fake_seconds(void) { return (uint32_t)(g_now / 32768u) + 1000; }

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

typedef struct { const char *name; int frames; int min_work, max_work; int spike_every, spike_work; double rate; uint32_t wrap; } Scn;

static int run(const Scn *s, int *failed)
{
    g_now = 0; g_rate = s->rate; g_wrap_offset = s->wrap; rng = 12345;
    pacer_init(fake_ticks, fake_seconds, 32768u);

    int skip = 0, frames = 0;
    uint64_t t_start = 0; int started = 0;
    uint64_t t_after_cal = 0; int frames_after_cal = 0;
    double max_jitter_ms = 0, last_t = 0; int jit_n = 0;
    for (int f = 0; f < s->frames; f++) {
        /* simulated work: game logic + (unless skipped) rendering + blit */
        uint32_t work = s->min_work + (rnd() % (s->max_work - s->min_work + 1));
        if (skip) work = work / 3 + 1;
        if (s->spike_every && f > 0 && f % s->spike_every == 0) work += s->spike_work;
        g_now += work;
        skip = pacer_wait();
        frames++;
        if (!started && f == 5) { started = 1; t_start = g_now; }
        if (!t_after_cal && g_now >= 12u * 32768u) { t_after_cal = g_now; frames_after_cal = frames; }   /* measure once calibration (<= ~10 s) is over */
        if (f > 600) { double dt = (g_now - last_t) * 1000.0 / 32768.0; if (jit_n > 0 && fabs(dt - 16.6667) > max_jitter_ms) max_jitter_ms = fabs(dt - 16.6667); jit_n++; }
        last_t = (double)g_now;
    }
    /* measure speed only after the calibration window (10 s) so a wrong-rate counter has been corrected */
    double secs_total = (double)(g_now - t_after_cal) / 32768.0;
    double fps = (frames - frames_after_cal) / secs_total;
    int ok = fabs(fps - 60.0) < 0.15;
    printf("%-44s fps(after 12s)=%7.3f  skipped=%-4u resyncs=%-2u recal=%d tps=%-6u  max|frame-16.67ms|=%5.2f  %s\n",
           s->name, fps, pacer_skipped_frames(), pacer_resyncs(), pacer_was_recalibrated(), pacer_ticks_per_second(),
           max_jitter_ms, ok ? "PASS" : "FAIL");
    if (!ok) (*failed)++;
    (void)t_start;
    return ok;
}

int main(void)
{
    int failed = 0;
    const Scn scns[] = {
        { "light load (3-6 ms work)",                    3600,  98, 197,   0,    0, 1.0, 0 },
        { "heavy load (8-14 ms work)",                   3600, 262, 459,   0,    0, 1.0, 0 },
        { "occasional 40 ms hiccups every 90 frames",    3600, 150, 300,  90, 1310, 1.0, 0 },
        { "overloaded: 18 ms work every frame",          3600, 590, 590,   0,    0, 1.0, 0 },
        { "counter starts 500 ticks before 32-bit wrap", 3600, 150, 300,   0,    0, 1.0, 0xFFFFFE0Cu },
        { "counter really runs at 2x nominal (65536 Hz)",3600, 150, 300,   0,    0, 2.0, 0 },
        { "counter really runs at 0.5x nominal",         4800, 150, 300,   0,    0, 0.5, 0 },
        { "counter 1.5% off nominal (re-calibrated)",  3600, 150, 300,   0,    0, 1.015, 0 },
    };
    for (unsigned i = 0; i < sizeof scns / sizeof scns[0]; i++) {
        int ok = run(&scns[i], &failed);
        (void)ok;
    }
    printf("%s\n", failed ? "SOME PACER TESTS FAILED" : "ALL PACER TESTS PASSED");
    return failed != 0;
}
