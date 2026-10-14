/*
 * platform.h - the narrow interface between the (unchanged) game logic + PPU and
 * the machine it runs on.  Two implementations exist:
 *     platform_nspire.c  - TI-Nspire CX II via the Ndless SDK
 *     platform_host.c    - Linux/macOS test harness (dumps frames, scripted input)
 */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>
#include <setjmp.h>

/* GBA-style pressed-key mask (bit0=A ... bit9=L), see shim/tonc.h */
uint16_t platform_read_keys(void);

/* Shows a message to the user (message box on the calculator). Usable before platform_init(). */
void platform_fatal(const char *message);

void platform_init(int argc, char **argv);
void platform_shutdown(void);

/* Copy a finished 320x240 RGB565 frame to the LCD. */
void platform_present(const uint16_t *frame);

/* Called once per game frame, after rendering: waits until the next 60 Hz
 * deadline, polls the quit key.  Returns non-zero when the *next* frame's
 * drawing should be skipped because the machine is running behind. */
int platform_pace(void);

/* Non-zero once the user asked to leave (ESC held / script finished). */
int platform_quit_requested(void);

/* Persistent save block (the GBA game kept it in cartridge SRAM). */
void platform_save_load(uint8_t *buf, uint32_t size);
void platform_save_store(const uint8_t *buf, uint32_t size);

/* Frame-time profiling for the FPS counter.  platform_ticks() is a free-running hardware tick
 * counter (always 0 on the PC build); platform_phase() reports how many ticks one phase of
 * the current frame took. */
enum { PH_LOGIC, PH_VBLANK, PH_RENDER, PH_PRESENT, PH_COUNT };
uint32_t platform_ticks(void);
void platform_phase(int phase, uint32_t ticks);

extern jmp_buf port_quit_jmp;      /* defined in frame.c; main() sets it */

#endif
