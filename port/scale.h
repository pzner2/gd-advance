/*
 * scale.h - stretches the 240x160 GBA picture to the full 320x240 LCD.
 *
 * render_frame() draws the picture into the middle of a 320x240 buffer
 * (VIEW_X0/VIEW_Y0 offset, see render.h).  scale_frame_to_full() reads that
 * window and writes a complete 320x240 RGB565 frame:
 *     width  240 -> 320  (4/3): every 3 source pixels  a b c -> a b b c
 *     height 160 -> 240  (3/2): every 2 source rows    r0 r1 -> r0 r1 r1
 * i.e. nearest-neighbour with the duplicated pixel/row in the middle of each
 * group, which is what a GBA emulator's "stretch to full screen" does.
 *
 * Cost: one pass of 80 x 80 groups (about 19 200 loop iterations) plus 80
 * 640-byte row copies - well under a millisecond on the calculator.
 */
#ifndef SCALE_H
#define SCALE_H

#include <stdint.h>

/* 1 = stretch to the full screen (default), 0 = centred 240x160 picture with borders. */
extern int scale_full_screen;

/* src: the 320x240 buffer filled by render_frame() (4-byte aligned).
 * dst: 320x240 RGB565 output, 4-byte aligned, must not overlap src. */
void scale_frame_to_full(const uint16_t *src, uint16_t *dst);

#endif
