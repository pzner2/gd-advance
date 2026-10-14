/*
 * render.c - software GBA picture-processing unit (the port's renderer).
 * See render.h for the list of supported features.
 *
 * The picture is built one scanline at a time, like the real PPU, so the
 * per-scanline HBlank palette trick of the level select still works.  Each line
 * is composed back to front straight into the RGB565 frame buffer ("painter's
 * algorithm"):
 *
 *     backdrop
 *     for priority 3 .. 0:   backgrounds of that priority (BG3 .. BG0)
 *                            then the sprites of that priority
 *
 * which gives exactly the GBA stacking order (lower priority number in front;
 * at equal priority sprites are in front of backgrounds and BG0 is in front of
 * BG1 ...).  Sprites are first resolved against each other per pixel (lower
 * priority number wins, then lower OAM index) in a small line buffer, as the
 * hardware does, and only then merged into the picture.
 *
 * Speed matters: the CX II's ARM926 runs at 396 MHz, so
 *   - palettes are converted to RGB565 once and cached (refreshed only when the
 *     palette RAM changes, e.g. from the HBlank handler);
 *   - window masks are handled as at most three horizontal spans per line;
 *   - background tile rows are decoded 8 pixels at a time and fully transparent
 *     rows are skipped;
 *   - the "which layer is underneath" bookkeeping needed for semi-transparent
 *     sprites is only done on frames that contain such sprites.
 *
 * Not implemented (not used by the game): window 1, the sprite window, mosaic,
 * and the BLDCNT brighten/darken/alpha effect modes (the game uses mode 0 plus
 * semi-transparent sprites; both are supported).
 */
#include "render.h"
#include "shim/tonc.h"

enum { L_BG0 = 0, L_BG1, L_BG2, L_BG3, L_OBJ, L_BACKDROP };

/* ------------------------------------------------------------ frame state */
static u16 f_dispcnt;
static u16 f_bgcnt[4], f_hofs[4], f_vofs[4];
static u16 f_win0h, f_win0v, f_winin, f_winout;
static u16 f_bldcnt, f_bldalpha;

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

static Spr f_spr[128];
static int f_nspr;
static int f_obj_1d;
static int f_has_semi;

/* ----------------------------------------------------------- line buffers */
static u16 obj_col[VIEW_W];          /* RGB565 of the winning sprite pixel      */
static u8  obj_pri[VIEW_W];          /* its priority, 4 = no sprite pixel here   */
static u8  obj_semi[VIEW_W];         /* 1 = semi-transparent sprite pixel        */
static int obj_dmin, obj_dmax;       /* dirty range of obj_pri (cheap clearing)  */
static int obj_pmin[4], obj_pmax[4]; /* conservative x range per sprite priority */
static u8  lid[VIEW_W];              /* layer on top of each pixel (only when needed) */

/* ---------------------------------------------------- palette (RGB565) cache */
static u16 pal565[512];              /* 0..255 background, 256..511 sprites */
static u32 pal_seen[256];

static inline u16 to565(u16 c)
{
    unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (u16)((r << 11) | (((g << 1) | (g >> 4)) << 5) | b);
}

static inline u16 to555(u16 c)
{
    return (u16)(((c >> 11) & 31) | (((c >> 6) & 31) << 5) | ((c & 31) << 10));
}

static void pal_refresh(void)
{
    const u32 *raw = (const u32 *)gba_pal;
    for (int i = 0; i < 256; i++) {
        const u32 v = raw[i];
        if (v != pal_seen[i]) {
            pal_seen[i] = v;
            pal565[2 * i]     = to565((u16)(v & 0x7FFF));
            pal565[2 * i + 1] = to565((u16)((v >> 16) & 0x7FFF));
        }
    }
}

/* -------------------------------------------------------------- backgrounds */
/* Paints pixels [xa, xb) of background `bg` on line y into row[]. */
static inline void paint_bg_impl(int bg, int y, int xa, int xb, u16 *row, const int track)
{
    const u16 cnt = f_bgcnt[bg];
    const int bpp8 = (cnt & 0x80) != 0;
    const int cbb  = (cnt >> 2) & 3;
    const int sbb  = (cnt >> 8) & 31;
    const int size = (cnt >> 14) & 3;
    const int wmask = (size & 1) ? 511 : 255;
    const int hmask = (size & 2) ? 511 : 255;

    const int sy = (y + (f_vofs[bg] & 0x1FF)) & hmask;
    const int ty = sy >> 3, py = sy & 7;

    int x = xa;
    int sx = (xa + (f_hofs[bg] & 0x1FF)) & wmask;

    while (x < xb) {
        const int tx = sx >> 3, px0 = sx & 7;
        int blk = 0;
        if (size == 1)      blk = tx >> 5;
        else if (size == 2) blk = ty >> 5;
        else if (size == 3) blk = (tx >> 5) + ((ty >> 5) << 1);

        const u16 *se = (const u16 *)(gba_vram + (((sbb + blk) & 31) * 0x800));
        const u16 e   = se[((ty & 31) << 5) | (tx & 31)];
        const int id  = e & 0x3FF;
        const int hf  = (e & 0x400) != 0;
        const int ppy = (e & 0x800) ? 7 - py : py;

        int n = 8 - px0;
        if (n > xb - x) n = xb - x;
        u16 *out = row + x;

        if (!bpp8) {
            const unsigned addr = cbb * 0x4000u + id * 32u + ppy * 4u;
            if (addr + 4 <= 0x10000u) {
                const u32 r = *(const u32 *)(gba_vram + addr);
                if (r) {                                   /* a fully transparent row costs nothing */
                    const u16 *pp = pal565 + ((e >> 12) & 15) * 16;
#define TILE_PX(k, sh) do { const unsigned ix_ = (r >> (sh)) & 15; \
                            if (ix_) { out[k] = pp[ix_]; if (track) lid[x + (k)] = (u8)bg; } } while (0)
                    if (n == 8) {
                        /* a whole tile row (px0 == 0, always the case after the first tile of a
                         * line): fully unrolled, constant shifts, no loop counter */
                        if (!hf) {
                            TILE_PX(0, 0);  TILE_PX(1, 4);  TILE_PX(2, 8);  TILE_PX(3, 12);
                            TILE_PX(4, 16); TILE_PX(5, 20); TILE_PX(6, 24); TILE_PX(7, 28);
                        } else {
                            TILE_PX(0, 28); TILE_PX(1, 24); TILE_PX(2, 20); TILE_PX(3, 16);
                            TILE_PX(4, 12); TILE_PX(5, 8);  TILE_PX(6, 4);  TILE_PX(7, 0);
                        }
                    } else if (!hf) {
                        u32 v = r >> (px0 * 4);
                        for (int i = 0; i < n; i++, v >>= 4) {
                            const unsigned idx = v & 15;
                            if (idx) { out[i] = pp[idx]; if (track) lid[x + i] = (u8)bg; }
                        }
                    } else {
                        int sh = (7 - px0) * 4;
                        for (int i = 0; i < n; i++, sh -= 4) {
                            const unsigned idx = (r >> sh) & 15;
                            if (idx) { out[i] = pp[idx]; if (track) lid[x + i] = (u8)bg; }
                        }
                    }
#undef TILE_PX
                }
            }
        } else {
            const unsigned addr = cbb * 0x4000u + id * 64u + ppy * 8u;
            if (addr + 8 <= 0x10000u) {
                const u8 *r8 = gba_vram + addr;
                for (int i = 0; i < n; i++) {
                    const unsigned idx = r8[hf ? 7 - (px0 + i) : px0 + i];
                    if (idx) { out[i] = pal565[idx]; if (track) lid[x + i] = (u8)bg; }
                }
            }
        }
        x += n;
        sx = (sx + n) & wmask;
    }
}

static void paint_bg(int bg, int y, int xa, int xb, u16 *row)        { paint_bg_impl(bg, y, xa, xb, row, 0); }
static void paint_bg_track(int bg, int y, int xa, int xb, u16 *row)  { paint_bg_impl(bg, y, xa, xb, row, 1); }

/* ----------------------------------------------------------------- sprites */
static const u8 spr_dim[4][4][2] = {
    { {8, 8},  {16, 16}, {32, 32}, {64, 64} },   /* square */
    { {16, 8}, {32, 8},  {32, 16}, {64, 32} },   /* wide   */
    { {8, 16}, {8, 32},  {16, 32}, {32, 64} },   /* tall   */
    { {0, 0},  {0, 0},   {0, 0},   {0, 0}   },   /* invalid */
};

static void parse_sprites(void)
{
    const OBJ_ATTR *oam = (const OBJ_ATTR *)gba_oam;
    f_nspr = 0;
    f_has_semi = 0;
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
        if (mode == 1)   { s->flags |= SF_SEMI; f_has_semi = 1; }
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

/* Index (0..15 / 0..255) of one texel of a sprite. */
static inline unsigned obj_texel(const Spr *s, int tx, int ty)
{
    const int tcol = tx >> 3, trow = ty >> 3;
    const int wt = s->w >> 3;
    unsigned id;
    if (s->flags & SF_8BPP) id = s->tile + (f_obj_1d ? trow * wt * 2 : trow * 32) + tcol * 2;
    else                    id = s->tile + (f_obj_1d ? trow * wt     : trow * 32) + tcol;
    id &= 0x3FF;
    const u8 *t = gba_vram + 0x10000;
    const int px = tx & 7, py = ty & 7;
    if (s->flags & SF_8BPP) return t[(id * 32 + py * 8 + px) & 0x7FFF];      /* odd ids would run past the sprite VRAM */
    unsigned b = t[id * 32 + py * 4 + (px >> 1)];
    return (px & 1) ? (b >> 4) : (b & 15);
}

static inline void obj_put(int sx, const Spr *s, u16 color)
{
    if (obj_pri[sx] != 4 && s->prio >= obj_pri[sx]) return;   /* lower priority number / lower OAM index wins */
    obj_col[sx]  = color;
    obj_pri[sx]  = s->prio;
    obj_semi[sx] = (s->flags & SF_SEMI) ? 1 : 0;
}

/* Resolves all sprites against each other for line y. Returns non-zero if any sprite pixel was drawn. */
static int render_obj_line(int y)
{
    int any = 0;
    for (int n = 0; n < f_nspr; n++) {
        const Spr *s = &f_spr[n];
        const int row = (y - s->y) & 0xFF;
        if (row >= s->bh) continue;

        int x0 = s->x, x1 = s->x + s->bw;
        if (x1 <= 0 || x0 >= VIEW_W) continue;
        if (x0 < 0) x0 = 0;
        if (x1 > VIEW_W) x1 = VIEW_W;

        const u16 *pal = pal565 + 256 + ((s->flags & SF_8BPP) ? 0 : s->pal * 16);

        if (!s->affine) {
            const int ty = (s->flags & SF_VFLIP) ? s->h - 1 - row : row;
            const int trow = ty >> 3, py = ty & 7;
            const int wt = s->w >> 3;
            const int hflip = (s->flags & SF_HFLIP) != 0;
            const int is8 = (s->flags & SF_8BPP) != 0;
            int last_tc = -1;
            u32 r4 = 0;
            const u8 *r8 = gba_vram;
            for (int sx = x0; sx < x1; sx++) {
                int px = sx - s->x;
                if (hflip) px = s->w - 1 - px;
                const int tc = px >> 3;
                if (tc != last_tc) {
                    last_tc = tc;
                    unsigned id;
                    if (is8) id = s->tile + (f_obj_1d ? trow * wt * 2 : trow * 32) + tc * 2;
                    else     id = s->tile + (f_obj_1d ? trow * wt     : trow * 32) + tc;
                    id &= 0x3FF;
                    if (is8) r8 = gba_vram + 0x10000 + ((id * 32 + py * 8) & 0x7FFF);
                    else     r4 = *(const u32 *)(gba_vram + 0x10000 + id * 32 + py * 4);
                }
                const unsigned idx = is8 ? r8[px & 7] : ((r4 >> ((px & 7) * 4)) & 15);
                if (idx) { obj_put(sx, s, pal[idx]); any = 1; }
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
                const unsigned idx = obj_texel(s, u, v);
                if (idx) { obj_put(sx, s, pal[idx]); any = 1; }
            }
        }

        if (x0 < obj_pmin[s->prio]) obj_pmin[s->prio] = x0;
        if (x1 - 1 > obj_pmax[s->prio]) obj_pmax[s->prio] = x1 - 1;
        if (x0 < obj_dmin) obj_dmin = x0;
        if (x1 - 1 > obj_dmax) obj_dmax = x1 - 1;
    }
    return any;
}

static inline void obj_line_reset(void)
{
    for (int x = obj_dmin; x <= obj_dmax; x++) obj_pri[x] = 4;
    obj_dmin = VIEW_W; obj_dmax = -1;
    for (int p = 0; p < 4; p++) { obj_pmin[p] = VIEW_W; obj_pmax[p] = -1; }
}

/* ---------------------------------------------------------------- windows */
static inline int in_range(int v, int lo, int hi, int limit)
{
    if (hi > limit) hi = limit;
    if (lo > hi)  return v >= lo || v < hi;   /* wrapped window */
    return v >= lo && v < hi;
}

typedef struct { int n; int x0[3], x1[3], mask[3]; } Segs;

/* Splits line y into at most three spans with a constant layer-enable mask. */
static void build_segments(int y, Segs *sg)
{
    sg->n = 0;
#define SEG(a, b, m) do { if ((b) > (a)) { sg->x0[sg->n] = (a); sg->x1[sg->n] = (b); sg->mask[sg->n] = (m); sg->n++; } } while (0)
    if (!(f_dispcnt & DCNT_WIN0)) { SEG(0, VIEW_W, 0x3F); return; }

    const int out = f_winout & 0x3F, in = f_winin & 0x3F;
    if (!in_range(y, f_win0v >> 8, f_win0v & 0xFF, VIEW_H)) { SEG(0, VIEW_W, out); return; }

    const int left = f_win0h >> 8;
    int right = f_win0h & 0xFF;
    if (right > VIEW_W) right = VIEW_W;
    if (left > right) {                          /* wrapped: x >= left || x < right */
        const int l = left < VIEW_W ? left : VIEW_W;
        SEG(0, right, in); SEG(right, l, out); SEG(l, VIEW_W, in);
    } else {
        SEG(0, left, out); SEG(left, right, in); SEG(right, VIEW_W, out);
    }
#undef SEG
}

/* ------------------------------------------------------------ compositing */
static inline u16 alpha_blend565(u16 a565, u16 b565, int eva, int evb)
{
    const u16 a = to555(a565), b = to555(b565);
    int r  = ((a & 31)         * eva + (b & 31)         * evb) >> 4;
    int g  = (((a >> 5) & 31)  * eva + ((b >> 5) & 31)  * evb) >> 4;
    int bl = (((a >> 10) & 31) * eva + ((b >> 10) & 31) * evb) >> 4;
    if (r > 31) r = 31;
    if (g > 31) g = 31;
    if (bl > 31) bl = 31;
    return to565((u16)(r | (g << 5) | (bl << 10)));
}

/* Merges the sprite pixels of priority p into the line. */
static void merge_obj(int p, u16 *row, const Segs *sg, const int track, const int bot_mask, const int eva, const int evb)
{
    if (obj_pmax[p] < obj_pmin[p]) return;
    for (int s = 0; s < sg->n; s++) {
        if (!(sg->mask[s] & WIN_OBJ)) continue;
        int a = sg->x0[s] > obj_pmin[p] ? sg->x0[s] : obj_pmin[p];
        int b = sg->x1[s] < obj_pmax[p] + 1 ? sg->x1[s] : obj_pmax[p] + 1;
        const int blend_ok = (sg->mask[s] & WIN_BLD) != 0;
        for (int x = a; x < b; x++) {
            if (obj_pri[x] != p) continue;
            u16 c = obj_col[x];
            if (track && obj_semi[x] && blend_ok && (bot_mask & (1 << lid[x])))
                c = alpha_blend565(c, row[x], eva, evb);
            row[x] = c;
            if (track) lid[x] = L_OBJ;
        }
    }
}

void render_frame(uint16_t *dst)
{
    /* Latch the registers once per frame; only palette RAM may change between lines. */
    f_dispcnt = REG_DISPCNT;
    f_bgcnt[0] = REG_BG0CNT; f_bgcnt[1] = REG_BG1CNT; f_bgcnt[2] = REG_BG2CNT; f_bgcnt[3] = REG_BG3CNT;
    f_hofs[0] = REG_BG0HOFS; f_hofs[1] = REG_BG1HOFS; f_hofs[2] = REG_BG2HOFS; f_hofs[3] = REG_BG3HOFS;
    f_vofs[0] = REG_BG0VOFS; f_vofs[1] = REG_BG1VOFS; f_vofs[2] = REG_BG2VOFS; f_vofs[3] = REG_BG3VOFS;
    f_win0h = REG_WIN0H; f_win0v = REG_WIN0V;
    f_winin = REG_WININ; f_winout = REG_WINOUT;
    f_bldcnt = REG_BLDCNT; f_bldalpha = REG_BLDALPHA;

    pal_refresh();
    parse_sprites();

    /* backgrounds grouped by priority; within a priority BG0 is in front of BG1 ... */
    int by_prio[4][4], by_prio_n[4] = {0, 0, 0, 0};
    for (int bg = 0; bg < 4; bg++) {
        if (!(f_dispcnt & (DCNT_BG0 << bg))) continue;
        const int p = f_bgcnt[bg] & 3;
        by_prio[p][by_prio_n[p]++] = bg;
    }

    const int bot_mask = (f_bldcnt >> 8) & 0x3F;
    int eva = f_bldalpha & 31, evb = (f_bldalpha >> 8) & 31;
    if (eva > 16) eva = 16;
    if (evb > 16) evb = 16;
    const int track = f_has_semi && bot_mask;           /* need to know the layer under semi-transparent sprites */

    for (int x = 0; x < VIEW_W; x++) obj_pri[x] = 4;
    obj_dmin = VIEW_W; obj_dmax = -1;
    for (int p = 0; p < 4; p++) { obj_pmin[p] = VIEW_W; obj_pmax[p] = -1; }

    for (int y = 0; y < VIEW_H; y++) {
        u16 *row = dst + (VIEW_Y0 + y) * LCD_W + VIEW_X0;

        Segs sg;
        build_segments(y, &sg);

        /* backdrop */
        const u16 bd = pal565[0];
        {
            u32 *w = (u32 *)row;
            const u32 v = (u32)bd | ((u32)bd << 16);
            for (int i = 0; i < VIEW_W / 2; i++) w[i] = v;
        }
        if (track) for (int x = 0; x < VIEW_W; x++) lid[x] = L_BACKDROP;

        const int have_obj = f_nspr ? render_obj_line(y) : 0;

        for (int p = 3; p >= 0; p--) {
            for (int k = by_prio_n[p] - 1; k >= 0; k--) {          /* BG3 first ... BG0 last */
                const int bg = by_prio[p][k];
                for (int s = 0; s < sg.n; s++) {
                    if (!(sg.mask[s] & (1 << bg))) continue;
                    if (track) paint_bg_track(bg, y, sg.x0[s], sg.x1[s], row);
                    else       paint_bg(bg, y, sg.x0[s], sg.x1[s], row);
                }
            }
            if (have_obj) merge_obj(p, row, &sg, track, bot_mask, eva, evb);
        }

        if (have_obj || obj_dmax >= 0) obj_line_reset();

        /* HBlank IRQ: fires after the visible part of the line; affects the next line. */
        if (render_hblank_enabled && render_hblank_handler) {
            REG_VCOUNT = (u16)y;
            render_hblank_handler();
            pal_refresh();
        }
    }
    REG_VCOUNT = VIEW_H;
}
