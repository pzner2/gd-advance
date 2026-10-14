/*
 * pacer.h - locks the game to 60 frames per second.
 *
 * The pacer sits on top of any free-running hardware tick counter (the Nspire
 * back end feeds it a 32 kHz timer).  It keeps an absolute 16.16 fixed-point
 * deadline for every frame, so rounding errors never accumulate: over any
 * period the number of frames is exactly 60 x elapsed seconds.
 *
 *  - waits (busy-polls the counter) until the frame deadline;
 *  - if a frame runs late it asks the caller to skip DRAWING the next frame(s)
 *    (game logic keeps running at full speed, at most PACER_MAX_SKIP in a row);
 *  - if the machine stalls for more than 3 frames it re-synchronises instead of
 *    trying to catch up with a burst of fast frames;
 *  - self-calibrates the counter rate against a 1 Hz wall clock, so a counter
 *    that does not run at the assumed rate cannot make the game run too fast.
 */
#ifndef PACER_H
#define PACER_H

#include <stdint.h>

#define PACER_TARGET_FPS  60
#define PACER_MAX_SKIP    2

typedef uint32_t (*pacer_ticks_fn)(void);     /* free-running counter, counts UP, wraps at 2^32 */
typedef uint32_t (*pacer_seconds_fn)(void);   /* wall-clock seconds, or NULL if there is none   */

void     pacer_init(pacer_ticks_fn ticks, pacer_seconds_fn seconds, uint32_t ticks_per_second);

/* Blocks until the next frame boundary. Returns 1 if the caller should skip
 * drawing the next frame because this one finished a whole frame late. */
int      pacer_wait(void);

/* Diagnostics */
uint32_t pacer_ticks_per_second(void);   /* rate currently in use (nominal or calibrated) */
int      pacer_was_recalibrated(void);
uint32_t pacer_frames(void);
uint32_t pacer_skipped_frames(void);
uint32_t pacer_resyncs(void);

#endif
