/* overlay.c - see overlay.h */
#include "overlay.h"
#include "render.h"            /* LCD_W, LCD_H */
#include "font5x7.h"

#define BAR_H      8
#define COL_TRACK  0x2104u     /* dark grey  (RGB565) */
#define COL_FILL   0xF800u     /* red        (RGB565) */

void overlay_fill_rect(uint16_t *buf, int x, int y, int w, int h, uint16_t color)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_W) w = LCD_W - x;
    if (y + h > LCD_H) h = LCD_H - y;
    if (w <= 0 || h <= 0) return;

    for (int row = 0; row < h; row++) {
        uint16_t *p = buf + (y + row) * LCD_W + x;
        for (int col = 0; col < w; col++) p[col] = color;
    }
}

void overlay_quit_bar(uint16_t *buf, int held, int needed)
{
    if (needed <= 0) return;
    if (held > needed) held = needed;
    if (held < 0) held = 0;
    overlay_fill_rect(buf, 0, LCD_H - BAR_H, LCD_W, BAR_H, COL_TRACK);
    overlay_fill_rect(buf, 0, LCD_H - BAR_H, (LCD_W * held) / needed, BAR_H, COL_FILL);
}

int overlay_text_width(const char *s, int scale)
{
    int n = 0;
    while (s[n]) n++;
    return n ? (n * 6 - 1) * scale : 0;
}

int overlay_text(uint16_t *buf, int x, int y, const char *s, uint16_t fg, int bg, int scale)
{
    if (scale < 1) scale = 1;
    if (bg >= 0)
        overlay_fill_rect(buf, x - scale, y - scale, overlay_text_width(s, scale) + 2 * scale, 7 * scale + 2 * scale, (uint16_t)bg);

    for (; *s; s++) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;                /* lower case -> upper case glyph */
        if (ch < 0x20 || ch > 0x5F) ch = '?';
        const uint8_t *g = font5x7[ch - 0x20];
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (g[col] & (1u << row))
                    overlay_fill_rect(buf, x + col * scale, y + row * scale, scale, scale, fg);
        x += 6 * scale;
    }
    return x;
}
