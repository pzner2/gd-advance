/*
 * overlay.h - tiny drawing helpers for on-screen overlays (quit bar now; FPS counter and
 * the settings menu build on them).  They draw straight into a finished 320x240 RGB565
 * frame, clip to the screen, and never allocate.
 */
#ifndef OVERLAY_H
#define OVERLAY_H

#include <stdint.h>

/* Fills a w x h rectangle at (x,y); anything outside the 320x240 frame is clipped. */
void overlay_fill_rect(uint16_t *buf, int x, int y, int w, int h, uint16_t color);

/* Progress bar along the bottom edge: a dark track with a red fill that is
 * held/needed of the screen width wide.  Shown while ESC is held to quit. */
void overlay_quit_bar(uint16_t *buf, int held, int needed);

/* Text with the 5x7 font (font5x7.h).  (x,y) is the top-left of the first glyph; each glyph
 * advances 6*scale pixels.  bg < 0: transparent; otherwise a box of that RGB565 colour is
 * painted behind the text (1 scaled pixel of padding on every side).  Returns the x just
 * after the last glyph. */
int overlay_text(uint16_t *buf, int x, int y, const char *s, uint16_t fg, int bg, int scale);

/* Width in pixels of s at the given scale (without padding). */
int overlay_text_width(const char *s, int scale);

#endif
