/*
 * render_fuzz.c - differential test: the optimised renderer (port/render.c) against the
 * straightforward per-pixel reference renderer (tests/render_ref.c, the first, visually
 * verified implementation) on thousands of random GBA states.
 *
 * Random VRAM / palette / OAM / registers are generated within the feature set both
 * renderers support (mode 0, windows 0 only, no BLDCNT effect modes, mosaic off).
 * Every output pixel, the palette RAM after the frame (HBlank handler side effects) and
 * REG_VCOUNT must match exactly.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../port/render.h"
#include "../port/shim/tonc.h"

void ref_render_frame(uint16_t *dst);

static uint32_t rs = 1;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int chance(int percent) { return (int)(rnd() % 100) < percent; }

/* HBlank handler like the level select's: rewrites palette entries depending on the line. */
static void test_hblank(void)
{
    u16 v = REG_VCOUNT;
    pal_bg_mem[0] = (u16)((v * 7) & 0x7FFF);
    pal_bg_mem[(v * 3) & 255] = (u16)(v * 131);
    pal_obj_mem[(v * 5) & 255] = (u16)(v * 77);
}

static void random_state(void)
{
    const int density = 1 + (int)(rnd() % 100);                   /* % of non-zero vram bytes */
    for (int i = 0; i < GBA_VRAM_SIZE; i++) gba_vram[i] = chance(density) ? (u8)rnd() : 0;
    for (int i = 0; i < GBA_PAL_SIZE; i++)  gba_pal[i] = (u8)rnd();
    for (int i = 0; i < GBA_OAM_SIZE; i += 2) { gba_oam[i] = (u8)rnd(); gba_oam[i + 1] = (u8)rnd(); }

    /* sparser, more plausible sprites: hide most of them */
    OBJ_ATTR *o = (OBJ_ATTR *)gba_oam;
    int visible = (int)(rnd() % 40);
    for (int i = 0; i < 128; i++) {
        if (i >= visible && chance(80)) o[i].attr0 = (u16)(ATTR0_HIDE | (rnd() & 0xFF));
        else {
            o[i].attr0 = (u16)(rnd() & 0xFFFF);
            if (chance(50)) o[i].attr0 &= (u16)~0x0800;            /* fewer obj-window sprites */
            o[i].attr0 &= (u16)~0x1000;                            /* no mosaic flag (ignored by both) */
        }
    }

    u16 dc = (u16)(DCNT_MODE0 | (chance(80) ? DCNT_OBJ : 0) | (chance(70) ? DCNT_OBJ_1D : 0));
    for (int b = 0; b < 4; b++) if (chance(75)) dc |= (u16)(DCNT_BG0 << b);
    if (chance(60)) dc |= DCNT_WIN0;
    REG_DISPCNT = dc;

    volatile u16 *cnt[4] = { &REG_BG0CNT, &REG_BG1CNT, &REG_BG2CNT, &REG_BG3CNT };
    volatile u16 *hs[4] = { &REG_BG0HOFS, &REG_BG1HOFS, &REG_BG2HOFS, &REG_BG3HOFS };
    volatile u16 *vs[4] = { &REG_BG0VOFS, &REG_BG1VOFS, &REG_BG2VOFS, &REG_BG3VOFS };
    for (int b = 0; b < 4; b++) {
        *cnt[b] = (u16)(rnd() & 0xFFFF);
        *hs[b] = (u16)(rnd() & 0x3FF);
        *vs[b] = (u16)(rnd() & 0x3FF);
    }
    switch (rnd() % 4) {                                          /* window edges incl. wrapped / >240 / empty */
    case 0: REG_WIN0H = (u16)(rnd() & 0xFFFF); REG_WIN0V = (u16)(rnd() & 0xFFFF); break;
    case 1: { int l = rnd() % 240, r = l + rnd() % (241 - l); REG_WIN0H = (u16)((l << 8) | r); REG_WIN0V = (u16)((0 << 8) | 160); } break;
    case 2: REG_WIN0H = (u16)((120 << 8) | 120); REG_WIN0V = (u16)((10 << 8) | 150); break;
    default: REG_WIN0H = SCREEN_WIDTH; REG_WIN0V = SCREEN_HEIGHT; break;
    }
    REG_WININ  = (u16)(rnd() & 0x3F3F);
    REG_WINOUT = (u16)(rnd() & 0x3F3F);
    REG_BLDCNT = (u16)(((rnd() & 0x3F) << 8) | (rnd() & 0x3F));  /* targets random, mode bits stay 0 */
    REG_BLDALPHA = (u16)(rnd() & 0x1F1F);
    REG_VCOUNT = 0;

    render_hblank_handler = test_hblank;
    render_hblank_enabled = chance(40);
}

int main(int argc, char **argv)
{
    int iters = argc > 1 ? atoi(argv[1]) : 3000;
    static uint16_t A[LCD_W * LCD_H] __attribute__((aligned(32))), B[LCD_W * LCD_H] __attribute__((aligned(32)));
    static u8 s_vram[GBA_VRAM_SIZE], s_pal[GBA_PAL_SIZE], s_oam[GBA_OAM_SIZE], s_io[GBA_IO_SIZE];
    int bad = 0;
    for (int it = 0; it < iters && bad < 5; it++) {
        rs = 0x9E3779B9u * (uint32_t)(it + 1);
        random_state();
        memcpy(s_vram, gba_vram, sizeof s_vram); memcpy(s_pal, gba_pal, sizeof s_pal);
        memcpy(s_oam, gba_oam, sizeof s_oam);   memcpy(s_io, gba_io, sizeof s_io);

        memset(A, 0, sizeof A); memset(B, 0, sizeof B);
        ref_render_frame(A);
        static u8 refpal[GBA_PAL_SIZE]; memcpy(refpal, gba_pal, sizeof refpal);
        u16 refvc = REG_VCOUNT;

        memcpy(gba_vram, s_vram, sizeof s_vram); memcpy(gba_pal, s_pal, sizeof s_pal);
        memcpy(gba_oam, s_oam, sizeof s_oam);   memcpy(gba_io, s_io, sizeof s_io);
        render_frame(B);

        int diff = 0, first = -1;
        for (int y = 0; y < VIEW_H; y++)
            for (int x = 0; x < VIEW_W; x++) {
                int i = (VIEW_Y0 + y) * LCD_W + VIEW_X0 + x;
                if (A[i] != B[i]) { if (!diff) first = i; diff++; }
            }
        int paldiff = memcmp(refpal, gba_pal, sizeof refpal) != 0;
        int vcdiff = refvc != REG_VCOUNT;
        for (int i = 0; i < LCD_W * LCD_H; i++) {                  /* nothing outside the 240x160 view may be touched */
            int x = i % LCD_W, y = i / LCD_W;
            if ((x < VIEW_X0 || x >= VIEW_X0 + VIEW_W || y < VIEW_Y0 || y >= VIEW_Y0 + VIEW_H) && B[i]) { diff++; first = i; break; }
        }
        if (diff || paldiff || vcdiff) {
            bad++;
            printf("MISMATCH iteration %d: %d pixels differ (first at x=%d y=%d: ref %04x new %04x), palette %s, vcount %s\n",
                   it, diff, first >= 0 ? first % LCD_W - VIEW_X0 : -1, first >= 0 ? first / LCD_W - VIEW_Y0 : -1,
                   first >= 0 ? A[first] : 0, first >= 0 ? B[first] : 0, paldiff ? "DIFFERS" : "same", vcdiff ? "DIFFERS" : "same");
        }
    }
    printf("%s (%d random states)\n", bad ? "DIFFERENTIAL TEST FAILED" : "ALL RANDOM STATES MATCH THE REFERENCE RENDERER", iters);
    return bad != 0;
}
