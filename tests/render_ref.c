/*
 * render.c - software GBA picture-processing unit ("render.c").
 * See render.h for the list of supported features.
 *
 * Rendering is scanline based, exactly like the real PPU, so the per-scanline
 * HBlank palette trick used by the level select still works:
 *    for each line:  BG0..3 line buffers  +  sprite line buffer
 *                    -> window / priority / blend compositing -> RGB565
 *                    -> HBlank callback (may poke palette RAM for the next line)
 */
#include "render.h"
#include "shim/tonc.h"

#define TRANSP 0x8000u            /* marker bit: "no pixel here" in line buffers */

enum { L_BG0 = 0, L_BG1, L_BG2, L_BG3, L_OBJ, L_BACKDROP };

/* ------------------------------------------------------------ frame state */
static u16 f_dispcnt;
static u16 f_bgcnt[4], f_hofs[4], f_vofs[4];
static u16 f_win0h, f_win0v, f_win1h, f_win1v, f_winin, f_winout;
static u16 f_bldcnt, f_bldalpha, f_bldy;

typedef struct {
    s16 x;          /* signed 9 bit */
    u8  y;          /* 0..255 */
    u8  w, h;       /* sprite size in pixels */
    u8  bw, bh;     /* bounding box (doubled for double-size affine) */
    u8  affine, flags;
    u8  prio, pal;
    u16 tile;
    s16 pa, pb, pc, pd;
} Spr;
#define SF_8BPP  1
#define SF_SEMI  2
#define SF_HFLIP 4
#define SF_VFLIP 8

static Spr  f_spr[128];
static int  f_nspr;
static int  f_obj_1d;

/* ----------------------------------------------------------- line buffers */
static u16 bg_line[4][VIEW_W];
static u16 obj_col[VIEW_W];
static u8  obj_pri[VIEW_W];
static u8  obj_semi[VIEW_W];

/* -------------------------------------------------------- small utilities */
static inline const u16 *pal_bg(void)  { return (const u16*)gba_pal; }
static inline const u16 *pal_obj(void) { return (const u16*)(gba_pal + 0x200); }

static inline u16 to565(u16 c)
{
    unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (u16)((r << 11) | (((g << 1) | (g >> 4)) << 5) | b);
}

/* ------------------------------------------------------------- backgrounds */
static void render_bg_line(int bg, int y, u16 *out)
{
    const u16 cnt = f_bgcnt[bg];
    const int bpp8 = (cnt & 0x80) != 0;
    const int cbb  = (cnt >> 2) & 3;
    const int sbb  = (cnt >> 8) & 31;
    const int size = (cnt >> 14) & 3;
    const int wmask = (size & 1) ? 511 : 255;
    const int hmask = (size & 2) ? 511 : 255;
    const u16 *pal = pal_bg();

    const int sy = (y + (f_vofs[bg] & 0x1FF)) & hmask;
    const int ty = sy >> 3, py = sy & 7;

    int x = 0;
    int sx = f_hofs[bg] & wmask;

    while (x < VIEW_W) {
        const int tx = sx >> 3, px0 = sx & 7;
        int blk = 0;
        if (size == 1)      blk = tx >> 5;
        else if (size == 2) blk = ty >> 5;
        else if (size == 3) blk = (tx >> 5) + ((ty >> 5) << 1);

        const u16 *se = (const u16*)(gba_vram + (((sbb + blk) & 31) * 0x800));
        const u16 e   = se[((ty & 31) << 5) | (tx & 31)];
        const int id  = e & 0x3FF;
        const int hf  = (e & 0x400) != 0;
        const int vf  = (e & 0x800) != 0;
        const int ppy = vf ? 7 - py : py;

        int n = 8 - px0;
        if (n > VIEW_W - x) n = VIEW_W - x;

        if (!bpp8) {
            const unsigned addr = cbb * 0x4000u + id * 32u + ppy * 4u;
            const int pb = (e >> 12) & 15;
            if (addr + 4 > 0x10000u) {
                for (int i = 0; i < n; i++) out[x + i] = TRANSP;
            } else {
                const u32 row = *(const u32*)(gba_vram + addr);
                const u16 *pp = pal + pb * 16;
                for (int i = 0; i < n; i++) {
                    int px = px0 + i;
                    if (hf) px = 7 - px;
                    unsigned idx = (row >> (px * 4)) & 15;
                    out[x + i] = idx ? (u16)(pp[idx] & 0x7FFF) : TRANSP;
                }
            }
        } else {
            const unsigned addr = cbb * 0x4000u + id * 64u + ppy * 8u;
            if (addr + 8 > 0x10000u) {
                for (int i = 0; i < n; i++) out[x + i] = TRANSP;
            } else {
                const u8 *row = gba_vram + addr;
                for (int i = 0; i < n; i++) {
                    int px = px0 + i;
                    if (hf) px = 7 - px;
                    unsigned idx = row[px];
                    out[x + i] = idx ? (u16)(pal[idx] & 0x7FFF) : TRANSP;
                }
            }
        }
        x += n;
        sx = (sx + n) & wmask;
    }
}

/* ----------------------------------------------------------------- sprites */
static const u8 spr_dim[4][4][2] = {
    { {8, 8},  {16, 16}, {32, 32}, {64, 64} },   /* square */
    { {16, 8}, {32, 8},  {32, 16}, {64, 32} },   /* wide   */
    { {8, 16}, {8, 32},  {16, 32}, {32, 64} },   /* tall   */
    { {0, 0},  {0, 0},   {0, 0},   {0, 0}   },   /* invalid */
};

static void parse_sprites(void)
{
    const OBJ_ATTR *oam = (const OBJ_ATTR*)gba_oam;
    f_nspr = 0;
    f_obj_1d = (f_dispcnt & DCNT_OBJ_1D) != 0;
    if (!(f_dispcnt & DCNT_OBJ)) return;

    for (int i = 0; i < 128; i++) {
        const u16 a0 = oam[i].attr0, a1 = oam[i].attr1, a2 = oam[i].attr2;
        const int aff = (a0 & 0x0100) != 0;
        if (!aff && (a0 & 0x0200)) continue;          /* hidden */
        const int mode = (a0 >> 10) & 3;
        if (mode >= 2) continue;                       /* obj-window / prohibited: not drawn */
        const int shape = (a0 >> 14) & 3;
        const int size  = (a1 >> 14) & 3;
        const int w = spr_dim[shape][size][0], h = spr_dim[shape][size][1];
        if (!w) continue;

        Spr *s = &f_spr[f_nspr++];
        s->y = (u8)(a0 & 0xFF);
        int x = a1 & 0x1FF; if (x >= 256) x -= 512;
        s->x = (s16)x;
        s->w = (u8)w; s->h = (u8)h;
        s->affine = (u8)aff;
        s->flags = 0;
        if (a0 & 0x2000) s->flags |= SF_8BPP;
        if (mode == 1)   s->flags |= SF_SEMI;
        s->prio = (u8)((a2 >> 10) & 3);
        s->pal  = (u8)((a2 >> 12) & 15);
        s->tile = (u16)(a2 & 0x3FF);
        if (aff) {
            const int dbl = (a0 & 0x0200) != 0;
            s->bw = (u8)(dbl ? w * 2 : w);
            s->bh = (u8)(dbl ? h * 2 : h);
            const int g = (a1 >> 9) & 31;
            s->pa = oam[g * 4 + 0].fill; s->pb = oam[g * 4 + 1].fill;
            s->pc = oam[g * 4 + 2].fill; s->pd = oam[g * 4 + 3].fill;
        } else {
            s->bw = (u8)w; s->bh = (u8)h;
            if (a1 & 0x1000) s->flags |= SF_HFLIP;
            if (a1 & 0x2000) s->flags |= SF_VFLIP;
            s->pa = s->pb = s->pc = s->pd = 0;
        }
    }
}

static inline unsigned obj_texel(const Spr *s, int tx, int ty)
{
    const int tcol = tx >> 3, trow = ty >> 3;
    const int wt = s->w >> 3;
    unsigned id;
    if (s->flags & SF_8BPP) id = s->tile + (f_obj_1d ? trow * wt * 2 : trow * 32) + tcol * 2;
    else                    id = s->tile + (f_obj_1d ? trow * wt     : trow * 32) + tcol;
    id &= 0x3FF;
    const u8 *t = gba_vram + 0x10000 + id * 32;
    const int px = tx & 7, py = ty & 7;
    if (s->flags & SF_8BPP) return gba_vram[0x10000 + ((id * 32 + py * 8 + px) & 0x7FFF)];
    unsigned b = t[py * 4 + (px >> 1)];
    return (px & 1) ? (b >> 4) : (b & 15);
}

static inline void obj_put(int sx, const Spr *s, unsigned idx)
{
    if (!idx) return;
    if (obj_col[sx] != TRANSP && s->prio >= obj_pri[sx]) return;   /* lower OAM index / prio wins */
    const u16 *pal = pal_obj();
    obj_col[sx]  = (u16)((s->flags & SF_8BPP ? pal[idx] : pal[s->pal * 16 + idx]) & 0x7FFF);
    obj_pri[sx]  = s->prio;
    obj_semi[sx] = (s->flags & SF_SEMI) ? 1 : 0;
}

static void render_obj_line(int y)
{
    for (int i = 0; i < VIEW_W; i++) { obj_col[i] = TRANSP; obj_pri[i] = 4; obj_semi[i] = 0; }

    for (int n = 0; n < f_nspr; n++) {
        const Spr *s = &f_spr[n];
        const int row = (y - s->y) & 0xFF;
        if (row >= s->bh) continue;

        int x0 = s->x, x1 = s->x + s->bw;
        if (x1 <= 0 || x0 >= VIEW_W) continue;
        if (x0 < 0) x0 = 0;
        if (x1 > VIEW_W) x1 = VIEW_W;

        if (!s->affine) {
            const int ty = (s->flags & SF_VFLIP) ? s->h - 1 - row : row;
            for (int sx = x0; sx < x1; sx++) {
                int px = sx - s->x;
                if (s->flags & SF_HFLIP) px = s->w - 1 - px;
                obj_put(sx, s, obj_texel(s, px, ty));
            }
        } else {
            const int cx = s->bw >> 1, cy = s->bh >> 1;
            const int dy = row - cy;
            const int hw = s->w >> 1, hh = s->h >> 1;
            for (int sx = x0; sx < x1; sx++) {
                const int dx = (sx - s->x) - cx;
                const int u = ((s->pa * dx + s->pb * dy) >> 8) + hw;
                const int v = ((s->pc * dx + s->pd * dy) >> 8) + hh;
                if (u < 0 || v < 0 || u >= s->w || v >= s->h) continue;
                obj_put(sx, s, obj_texel(s, u, v));
            }
        }
    }
}

/* ---------------------------------------------------------------- windows */
static inline int in_range(int v, int lo, int hi, int limit)
{
    if (hi > limit) hi = limit;
    if (lo > hi)  return v >= lo || v < hi;   /* wrapped window */
    return v >= lo && v < hi;
}

/* ------------------------------------------------------------ compositing */
static inline u16 alpha_blend(u16 a, u16 b, int eva, int evb)
{
    int r = ((a & 31)         * eva + (b & 31)         * evb) >> 4;
    int g = (((a >> 5) & 31)  * eva + ((b >> 5) & 31)  * evb) >> 4;
    int bl = (((a >> 10) & 31) * eva + ((b >> 10) & 31) * evb) >> 4;
    if (r > 31) r = 31;
    if (g > 31) g = 31;
    if (bl > 31) bl = 31;
    return (u16)(r | (g << 5) | (bl << 10));
}

static inline u16 fade_color(u16 c, int ey, int toward_white)
{
    int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    if (toward_white) {
        r += ((31 - r) * ey) >> 4; g += ((31 - g) * ey) >> 4; b += ((31 - b) * ey) >> 4;
    } else {
        r -= (r * ey) >> 4; g -= (g * ey) >> 4; b -= (b * ey) >> 4;
    }
    return (u16)(r | (g << 5) | (b << 10));
}

void ref_render_frame(uint16_t *dst)
{
    /* Latch the registers once per frame; only palette RAM may change between lines. */
    f_dispcnt = REG_DISPCNT;
    f_bgcnt[0] = REG_BG0CNT; f_bgcnt[1] = REG_BG1CNT; f_bgcnt[2] = REG_BG2CNT; f_bgcnt[3] = REG_BG3CNT;
    f_hofs[0] = REG_BG0HOFS; f_hofs[1] = REG_BG1HOFS; f_hofs[2] = REG_BG2HOFS; f_hofs[3] = REG_BG3HOFS;
    f_vofs[0] = REG_BG0VOFS; f_vofs[1] = REG_BG1VOFS; f_vofs[2] = REG_BG2VOFS; f_vofs[3] = REG_BG3VOFS;
    f_win0h = REG_WIN0H; f_win0v = REG_WIN0V; f_win1h = REG_WIN1H; f_win1v = REG_WIN1V;
    f_winin = REG_WININ; f_winout = REG_WINOUT;
    f_bldcnt = REG_BLDCNT; f_bldalpha = REG_BLDALPHA; f_bldy = REG_BLDY;

    parse_sprites();

    const int bg_on[4] = {
        (f_dispcnt & DCNT_BG0) != 0, (f_dispcnt & DCNT_BG1) != 0,
        (f_dispcnt & DCNT_BG2) != 0, (f_dispcnt & DCNT_BG3) != 0,
    };
    /* backgrounds grouped by priority; within a priority BG0 is in front of BG1... */
    int by_prio[4][4], by_prio_n[4] = {0, 0, 0, 0};
    for (int bg = 0; bg < 4; bg++) {
        if (!bg_on[bg]) continue;
        const int p = f_bgcnt[bg] & 3;
        by_prio[p][by_prio_n[p]++] = bg;
    }

    const int win0_on = (f_dispcnt & DCNT_WIN0) != 0;
    const int win1_on = (f_dispcnt & DCNT_WIN1) != 0;
    const int any_win = win0_on || win1_on;

    const int bld_mode = (f_bldcnt >> 6) & 3;
    const int top_mask = f_bldcnt & 0x3F;
    const int bot_mask = (f_bldcnt >> 8) & 0x3F;
    int eva = f_bldalpha & 31, evb = (f_bldalpha >> 8) & 31;
    if (eva > 16) eva = 16;
    if (evb > 16) evb = 16;
    int ey = f_bldy & 31; if (ey > 16) ey = 16;

    for (int y = 0; y < VIEW_H; y++) {
        for (int bg = 0; bg < 4; bg++)
            if (bg_on[bg]) render_bg_line(bg, y, bg_line[bg]);
        render_obj_line(y);

        /* window layer masks for this line */
        u8 winmask[VIEW_W];
        int use_win = any_win;
        if (any_win) {
            const int w0y = win0_on && in_range(y, f_win0v >> 8, f_win0v & 0xFF, VIEW_H);
            const int w1y = win1_on && in_range(y, f_win1v >> 8, f_win1v & 0xFF, VIEW_H);
            const u8 in0 = (u8)(f_winin & 0x3F), in1 = (u8)((f_winin >> 8) & 0x3F);
            const u8 out = (u8)(f_winout & 0x3F);
            for (int x = 0; x < VIEW_W; x++) {
                u8 m = out;
                if (w1y && in_range(x, f_win1h >> 8, f_win1h & 0xFF, VIEW_W)) m = in1;
                if (w0y && in_range(x, f_win0h >> 8, f_win0h & 0xFF, VIEW_W)) m = in0;
                winmask[x] = m;
            }
        }

        const u16 backdrop = (u16)(pal_bg()[0] & 0x7FFF);
        uint16_t *row = dst + (VIEW_Y0 + y) * LCD_W + VIEW_X0;

        for (int x = 0; x < VIEW_W; x++) {
            const int wm = use_win ? winmask[x] : 0x3F;
            u16 col[2] = { backdrop, backdrop };
            int id[2]  = { L_BACKDROP, L_BACKDROP };
            int found = 0;

            for (int p = 0; p < 4 && found < 2; p++) {
                if (obj_col[x] != TRANSP && obj_pri[x] == p && (wm & WIN_OBJ)) {
                    col[found] = obj_col[x]; id[found] = L_OBJ; found++;
                    if (found == 2) break;
                }
                for (int k = 0; k < by_prio_n[p] && found < 2; k++) {
                    const int bg = by_prio[p][k];
                    const u16 c = bg_line[bg][x];
                    if (c != TRANSP && (wm & (1 << bg))) {
                        col[found] = c; id[found] = bg; found++;
                    }
                }
            }

            u16 out = col[0];
            const int fx_ok = (wm & WIN_BLD) != 0;
            if (fx_ok) {
                if (id[0] == L_OBJ && obj_semi[x] && (bot_mask & (1 << id[1]))) {
                    out = alpha_blend(col[0], col[1], eva, evb);       /* semi-transparent sprite */
                } else if (top_mask & (1 << id[0])) {
                    if (bld_mode == 1) {
                        if (bot_mask & (1 << id[1])) out = alpha_blend(col[0], col[1], eva, evb);
                    } else if (bld_mode == 2) out = fade_color(col[0], ey, 1);
                    else if (bld_mode == 3)   out = fade_color(col[0], ey, 0);
                }
            }
            row[x] = to565(out);
        }

        /* HBlank IRQ: fires after the visible part of the line; affects the next line. */
        if (render_hblank_enabled && render_hblank_handler) {
            REG_VCOUNT = (u16)y;
            render_hblank_handler();
        }
    }
    REG_VCOUNT = VIEW_H;
}
