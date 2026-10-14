/* tonc_shim.c - storage for the emulated GBA memory map + a few libtonc routines. */
#include "tonc.h"
#include "../render.h"

u8 gba_vram[GBA_VRAM_SIZE] ALIGN4;
u8 gba_pal [GBA_PAL_SIZE]  ALIGN4;
u8 gba_oam [GBA_OAM_SIZE]  ALIGN4;
u8 gba_io  [GBA_IO_SIZE]   ALIGN4;

u16 __key_curr = 0, __key_prev = 0;
int __qran_seed = 42;           /* libtonc's default seed */

/* Same maths as blend_clr(): dst = a + (b - a) * alpha / 32, all channels at once. */
static inline u32 ror32(u32 v, unsigned n) { return (v >> n) | (v << (32 - n)); }
u16 port_blend_clr(u32 x, u32 y, u32 w)
{
    const u32 MASKLO = 0x03E07C1Fu;
    const u32 MASKHI = MASKLO << 5;
    x &= 0xFFFFu; y &= 0xFFFFu;
    u32 r4, r5, r0;
    r4 = MASKHI & (x << 5);
    r5 = MASKLO & y;
    r5 = r5 - (r4 >> 5);
    r4 = r5 * w + r4;
    r0 = MASKLO & (r4 >> 5);
    r4 = MASKHI & ror32(x, 11);
    r5 = MASKLO & ror32(y, 16);
    r5 = r5 - (r4 >> 5);
    r4 = r5 * w + r4;
    r4 = MASKLO & (r4 >> 5);
    r0 |= ror32(r4, 16);
    return (u16)r0;
}

void clr_blend_fast(COLOR *srca, COLOR *srcb, COLOR *dst, uint nclrs, u32 alpha)
{
    for (uint i = 0; i < nclrs; i++)
        dst[i] = port_blend_clr(srca[i], srcb[i], alpha);
}

/* ---- interrupts: only HBlank matters (the level-select gradient). ---- */
fnptr render_hblank_handler = 0;
int   render_hblank_enabled = 0;

void irq_init(fnptr isr) { (void)isr; }
fnptr irq_set(enum eIrqIndex id, fnptr isr, int prio)
{
    (void)prio;
    if (id == II_HBLANK) { fnptr old = render_hblank_handler; render_hblank_handler = isr; return old; }
    return 0;
}
void irq_enable(enum eIrqIndex id)  { if (id == II_HBLANK) render_hblank_enabled = 1; }
void irq_disable(enum eIrqIndex id) { if (id == II_HBLANK) render_hblank_enabled = 0; }

/* ---- BIOS ArcTan2 / ArcTan (bit-exact integer algorithm of the GBA BIOS) ---- */
static s32 bios_arctan(s32 i)
{
    s32 a = -((i * i) >> 14);
    s32 b = ((0xA9 * a) >> 14) + 0x390;
    b = ((b * a) >> 14) + 0x91C;
    b = ((b * a) >> 14) + 0xFB6;
    b = ((b * a) >> 14) + 0x16AA;
    b = ((b * a) >> 14) + 0x2081;
    b = ((b * a) >> 14) + 0x3651;
    b = ((b * a) >> 14) + 0xA2F9;
    return (i * b) >> 16;
}

s16 ArcTan2(s32 x, s32 y)
{
    s32 r;
    if (!y)  { r = (x >= 0) ? 0 : 0x8000; return (s16)r; }
    if (!x)  { r = (y >= 0) ? 0x4000 : 0xC000; return (s16)r; }
    if (y >= 0) {
        if (x >= 0) {
            if (x >= y) { r = bios_arctan((y << 14) / x); return (s16)r; }
        } else if (-x >= y) {
            r = bios_arctan((y << 14) / x) + 0x8000; return (s16)r;
        }
        r = 0x4000 - bios_arctan((x << 14) / y); return (s16)r;
    } else {
        if (x <= 0) {
            if (-x > -y) { r = bios_arctan((y << 14) / x) + 0x8000; return (s16)r; }
        } else if (x >= -y) {
            r = bios_arctan((y << 14) / x) + 0x10000; return (s16)r;
        }
        r = 0xC000 - bios_arctan((x << 14) / y); return (s16)r;
    }
}
