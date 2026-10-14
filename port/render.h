/*
 * render.h - software GBA picture-processing unit (the port's renderer).
 *
 * Reads the emulated VRAM / palette / OAM / IO registers that the game fills in
 * (see shim/tonc.h) and draws the 240x160 GBA picture, centred, into a
 * 320x240 RGB565 frame buffer (TI-Nspire LCD format).
 *
 * Implemented (everything Geometry Dash Advance uses):
 *   - Mode 0: four tiled backgrounds, 4bpp/8bpp, 32x32 / 64x32 / 32x64 / 64x64,
 *     per-tile H/V flip and palette bank, scroll registers
 *   - 128 hardware sprites: all 12 shape/size combos, 4bpp/8bpp, 1D/2D tile
 *     mapping, H/V flip, 32 affine matrices (rotate/scale, double-size),
 *     per-sprite priority, semi-transparent mode (alpha blend with the layer
 *     underneath)
 *   - Window 0: inside / outside layer masks, wrap-around edges, blend-enable bit
 *   - HBlank callback per scanline (palette gradient on the level select)
 *
 * Not implemented because the game never uses them: window 1, the sprite
 * window, mosaic, bitmap modes 3-5, affine backgrounds (modes 1/2) and the
 * BLDCNT brighten / darken / alpha effect modes.
 *
 * The output is checked pixel for pixel against a plain per-pixel reference
 * renderer on thousands of random GBA states (tests/render_fuzz.c).
 */
#ifndef RENDER_H
#define RENDER_H

#include <stdint.h>

#define LCD_W   320
#define LCD_H   240
#define VIEW_W  240
#define VIEW_H  160
#define VIEW_X0 ((LCD_W - VIEW_W) / 2)   /* 40 */
#define VIEW_Y0 ((LCD_H - VIEW_H) / 2)   /* 40 */

/* Renders one frame into dst (LCD_W*LCD_H RGB565 pixels, 4-byte aligned). Only the
 * centred 240x160 window is written; the caller clears the border once. */
void render_frame(uint16_t *dst);

/* HBlank emulation (set up through irq_set / irq_enable in shim/tonc_shim.c). */
typedef void (*render_fn)(void);
extern render_fn render_hblank_handler;
extern int    render_hblank_enabled;

#endif
