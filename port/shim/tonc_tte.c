/* tonc_tte.c - minimal screen-entry text engine (see tonc_tte.h). */
#include "tonc_tte.h"

static struct {
    SCR_ENTRY *dst;         /* first screen-entry of the (linear, 32 entries wide) text surface */
    const TFont *font;
    u16 special;            /* base screen entry added to every glyph id (tile base | palbank) */
    int cx, cy;             /* cursor, in pixels */
    int right;              /* right margin, in pixels */
} tc;

void tte_init_se(int bgnr, u16 bgcnt, SCR_ENTRY se0, u32 clrs, u32 bupofs,
                 const TFont *font, fnDrawg proc)
{
    (void)clrs; (void)bupofs; (void)proc;
    volatile u16 *regs[4] = { &REG_BG0CNT, &REG_BG1CNT, &REG_BG2CNT, &REG_BG3CNT };
    *regs[bgnr & 3] = bgcnt;

    tc.dst     = (SCR_ENTRY*)(gba_vram + ((bgcnt >> 8) & 31) * 0x800);
    tc.font    = font;
    tc.special = se0;
    tc.cx = tc.cy = 0;
    tc.right = 256;

    /* libtonc also loads the glyph tiles into the BG charblock (4bpp fonts: plain copy). */
    if (font && font->data && font->bpp == 4) {
        const unsigned cbb  = (bgcnt >> 2) & 3;
        const unsigned dst0 = cbb * 0x4000u + (se0 & SE_ID_MASK) * 32u;
        const unsigned len  = (unsigned)font->cellSize * font->charCount;
        if (dst0 + len <= 0x10000u) memcpy(gba_vram + dst0, font->data, len);
    }
}

void tte_set_special(u16 special) { tc.special = special; }
void tte_set_pos(int x, int y)    { tc.cx = x; tc.cy = y; }

static void plot_glyph(unsigned gid)
{
    const int tx = tc.cx >> 3, ty = tc.cy >> 3;
    if (tx < 0 || ty < 0 || ty >= 64 || tx >= 32) return;      /* stays inside two stacked screenblocks */
    tc.dst[ty * 32 + tx] = (SCR_ENTRY)(tc.special + gid);
}

int tte_write(const char *text)
{
    int n = 0;
    if (!text || !tc.font) return 0;
    const int cw = tc.font->charW ? tc.font->charW : 8;
    const int ch = tc.font->charH ? tc.font->charH : 8;
    for (const unsigned char *p = (const unsigned char*)text; *p; p++, n++) {
        if (*p == '\n') { tc.cx = 0; tc.cy += ch; continue; }
        if (*p == '\r') { tc.cx = 0; continue; }
        if (tc.cx + cw > tc.right) { tc.cx = 0; tc.cy += ch; }
        plot_glyph((unsigned)*p - tc.font->charOffset);
        tc.cx += cw;
    }
    return n;
}

void tte_erase_rect(int left, int top, int right, int bottom)
{
    for (int ty = top >> 3; ty < ((bottom + 7) >> 3); ty++)
        for (int tx = left >> 3; tx < ((right + 7) >> 3); tx++)
            if (tx >= 0 && tx < 32 && ty >= 0 && ty < 64)
                tc.dst[ty * 32 + tx] = tc.special;
}
