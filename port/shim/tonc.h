/*
 * tonc.h - drop-in replacement for the parts of libtonc that Geometry Dash
 * Advance uses, for the TI-Nspire CX II (Ndless) / host-test port.
 *
 * The GBA "hardware" (VRAM, palette RAM, OAM, I/O registers) is plain RAM here.
 * The game code keeps writing to it exactly as it did on the GBA; port/render.c
 * reads it back once per frame and rasterises the picture.
 *
 * Constant values and macro semantics follow libtonc (tonc_memmap.h,
 * tonc_memdef.h, tonc_oam.h, tonc_core.h, tonc_input.h) so the game's own
 * attribute / register maths behaves identically.
 */
#ifndef TONC_SHIM_H
#define TONC_SHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

/* ------------------------------------------------------------------ types */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef volatile u8  vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;
typedef volatile s8  vs8;
typedef volatile s16 vs16;
typedef volatile s32 vs32;
typedef unsigned int uint;

typedef s32 FIXED;
typedef u16 COLOR;
typedef u16 SCR_ENTRY;
typedef u8  BOOL_T;

#ifndef TRUE
#define TRUE  1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef NULL
#define NULL ((void*)0)
#endif

#define ALIGN(n)  __attribute__((aligned(n)))
#define ALIGN4    __attribute__((aligned(4)))
#define PACKED    __attribute__((packed))
#define INLINE    static inline
#define BIT(n)    (1 << (n))
#define ABS(a)    (((a) < 0) ? -(a) : (a))
#define SGN(a)    (((a) < 0) ? -1 : 1)
#define MIN(a,b)  (((a) < (b)) ? (a) : (b))
#define MAX(a,b)  (((a) > (b)) ? (a) : (b))
#define CLAMP(x, min, max) (((x) >= (max)) ? ((max)-1) : (((x) < (min)) ? (min) : (x)))
#define ARRAY_SIZE(arr) (sizeof(arr)/sizeof((arr)[0]))

/* Memory-section attributes: meaningless off the GBA. */
#define EWRAM_DATA
#define IWRAM_DATA
#define EWRAM_BSS
#define IWRAM_CODE
#define EWRAM_CODE
#define IWRAM_DATA

typedef struct TILE  { u32 data[8];  } ALIGN4 TILE, TILE4;
typedef struct TILE8 { u32 data[16]; } ALIGN4 TILE8;
typedef TILE   CHARBLOCK[512];
typedef TILE8  CHARBLOCK8[256];
typedef SCR_ENTRY SCREENBLOCK[1024];

typedef struct OBJ_ATTR {
    u16 attr0;
    u16 attr1;
    u16 attr2;
    s16 fill;
} ALIGN4 OBJ_ATTR;

typedef struct OBJ_AFFINE {
    u16 fill0[3]; s16 pa;
    u16 fill1[3]; s16 pb;
    u16 fill2[3]; s16 pc;
    u16 fill3[3]; s16 pd;
} ALIGN4 OBJ_AFFINE;

/* ----------------------------------------------------------- fake hardware */
#define GBA_VRAM_SIZE  0x18000
#define GBA_PAL_SIZE   0x400
#define GBA_OAM_SIZE   0x400
#define GBA_IO_SIZE    0x400

extern u8 gba_vram[GBA_VRAM_SIZE] ALIGN4;
extern u8 gba_pal [GBA_PAL_SIZE]  ALIGN4;
extern u8 gba_oam [GBA_OAM_SIZE]  ALIGN4;
extern u8 gba_io  [GBA_IO_SIZE]   ALIGN4;

#define MEM_VRAM      ((void*)gba_vram)
#define MEM_VRAM_OBJ  ((void*)(gba_vram + 0x10000))
#define MEM_PAL       ((void*)gba_pal)
#define MEM_PAL_OBJ   ((void*)(gba_pal + 0x200))
#define MEM_OAM       ((void*)gba_oam)
#define REG_BASE      ((void*)gba_io)

#define tile_mem      ((CHARBLOCK*)MEM_VRAM)
#define tile8_mem     ((CHARBLOCK8*)MEM_VRAM)
#define tile_mem_obj  ((CHARBLOCK*)MEM_VRAM_OBJ)
#define tile8_mem_obj ((CHARBLOCK8*)MEM_VRAM_OBJ)
#define se_mem        ((SCREENBLOCK*)MEM_VRAM)
#define pal_bg_mem    ((COLOR*)MEM_PAL)
#define pal_obj_mem   ((COLOR*)MEM_PAL_OBJ)
#define oam_mem       ((OBJ_ATTR*)MEM_OAM)
#define obj_mem       oam_mem
#define obj_aff_mem   ((OBJ_AFFINE*)MEM_OAM)

#define SCREEN_WIDTH  240
#define SCREEN_HEIGHT 160
#define SCREEN_WIDTH_T  30
#define SCREEN_HEIGHT_T 20

/* ------------------------------------------------------------- IO registers */
#define GBA_IO16(off) (*(vu16*)(gba_io + (off)))
#define GBA_IO32(off) (*(vu32*)(gba_io + (off)))

#define REG_DISPCNT   GBA_IO16(0x000)
#define REG_DISPSTAT  GBA_IO16(0x004)
#define REG_VCOUNT    GBA_IO16(0x006)
#define REG_BG0CNT    GBA_IO16(0x008)
#define REG_BG1CNT    GBA_IO16(0x00A)
#define REG_BG2CNT    GBA_IO16(0x00C)
#define REG_BG3CNT    GBA_IO16(0x00E)
#define REG_BG0HOFS   GBA_IO16(0x010)
#define REG_BG0VOFS   GBA_IO16(0x012)
#define REG_BG1HOFS   GBA_IO16(0x014)
#define REG_BG1VOFS   GBA_IO16(0x016)
#define REG_BG2HOFS   GBA_IO16(0x018)
#define REG_BG2VOFS   GBA_IO16(0x01A)
#define REG_BG3HOFS   GBA_IO16(0x01C)
#define REG_BG3VOFS   GBA_IO16(0x01E)
#define REG_WIN0H     GBA_IO16(0x040)
#define REG_WIN1H     GBA_IO16(0x042)
#define REG_WIN0V     GBA_IO16(0x044)
#define REG_WIN1V     GBA_IO16(0x046)
#define REG_WININ     GBA_IO16(0x048)
#define REG_WINOUT    GBA_IO16(0x04A)
#define REG_MOSAIC    GBA_IO16(0x04C)
#define REG_BLDCNT    GBA_IO16(0x050)
#define REG_BLDALPHA  GBA_IO16(0x052)
#define REG_BLDY      GBA_IO16(0x054)
#define REG_KEYINPUT  GBA_IO16(0x130)

/* --------------------------------------------------------- REG_DISPCNT bits */
#define DCNT_MODE0   0x0000
#define DCNT_MODE1   0x0001
#define DCNT_MODE2   0x0002
#define DCNT_MODE3   0x0003
#define DCNT_MODE4   0x0004
#define DCNT_MODE5   0x0005
#define DCNT_GB      0x0008
#define DCNT_PAGE    0x0010
#define DCNT_OAM_HBL 0x0020
#define DCNT_OBJ_2D  0x0000
#define DCNT_OBJ_1D  0x0040
#define DCNT_BLANK   0x0080
#define DCNT_BG0     0x0100
#define DCNT_BG1     0x0200
#define DCNT_BG2     0x0400
#define DCNT_BG3     0x0800
#define DCNT_OBJ     0x1000
#define DCNT_WIN0    0x2000
#define DCNT_WIN1    0x4000
#define DCNT_WINOBJ  0x8000

/* --------------------------------------------------------- REG_BGxCNT bits */
#define BG_MOSAIC     0x0040
#define BG_4BPP       0x0000
#define BG_8BPP       0x0080
#define BG_WRAP       0x2000
#define BG_REG_32x32  0x0000
#define BG_REG_64x32  0x4000
#define BG_REG_32x64  0x8000
#define BG_REG_64x64  0xC000
#define BG_PRIO(n)    ((n) & 3)
#define BG_CBB(n)     ((n) << 2)
#define BG_SBB(n)     ((n) << 8)

/* -------------------------------------------------------- screen entries */
#define SE_ID_MASK      0x03FF
#define SE_FLIP_MASK    0x0C00
#define SE_ID(n)        ((n) & SE_ID_MASK)
#define SE_HFLIP        0x0400
#define SE_VFLIP        0x0800
#define SE_FLIP_SHIFT   10
#define SE_FLIP(n)      ((n) << SE_FLIP_SHIFT)
#define SE_PALBANK_MASK 0xF000
#define SE_PALBANK_SHIFT 12
#define SE_PALBANK(n)   ((n) << SE_PALBANK_SHIFT)
#define SE_BUILD(id, pb, hflip, vflip) \
    ( ((id) & 0x03FF) | (((hflip) & 1) << 10) | (((vflip) & 1) << 11) | ((pb) << 12) )

/* ------------------------------------------------------------ OAM attributes */
#define ATTR0_Y_MASK     0x00FF
#define ATTR0_REG        0x0000
#define ATTR0_AFF        0x0100
#define ATTR0_HIDE       0x0200
#define ATTR0_AFF_DBL    0x0300
#define ATTR0_AFF_DBL_BIT 0x0200
#define ATTR0_MODE_MASK  0x0C00
#define ATTR0_BLEND      0x0400
#define ATTR0_WINDOW     0x0800
#define ATTR0_MOSAIC     0x1000
#define ATTR0_4BPP       0x0000
#define ATTR0_8BPP       0x2000
#define ATTR0_SHAPE_MASK 0xC000
#define ATTR0_SQUARE     0x0000
#define ATTR0_WIDE       0x4000
#define ATTR0_TALL       0x8000
#define ATTR0_Y(n)       ((n) & 0x00FF)

#define ATTR1_X_MASK     0x01FF
#define ATTR1_AFF_ID_MASK  0x3E00
#define ATTR1_AFF_ID_SHIFT 9
#define ATTR1_FLIP_MASK  0x3000
#define ATTR1_HFLIP      0x1000
#define ATTR1_VFLIP      0x2000
#define ATTR1_FLIP(n)    ((n) << 12)
#define ATTR1_SIZE_MASK  0xC000
#define ATTR1_SIZE_8     0x0000
#define ATTR1_SIZE_16    0x4000
#define ATTR1_SIZE_32    0x8000
#define ATTR1_SIZE_64    0xC000
#define ATTR1_X(n)       ((n) & 0x01FF)
#define ATTR1_AFF_ID(n)  ((n) << ATTR1_AFF_ID_SHIFT)

#define ATTR2_ID_MASK     0x03FF
#define ATTR2_ID_SHIFT    0
#define ATTR2_PRIO_MASK   0x0C00
#define ATTR2_PRIO_SHIFT  10
#define ATTR2_PALBANK_MASK  0xF000
#define ATTR2_PALBANK_SHIFT 12
#define ATTR2_ID(n)       ((n) & ATTR2_ID_MASK)
#define ATTR2_PRIO(n)     ((n) << ATTR2_PRIO_SHIFT)
#define ATTR2_PALBANK(n)  ((n) << ATTR2_PALBANK_SHIFT)

/* Shape+size combos used by the game's metasprite tables */
#define ATTR1_SIZE_8x8     ATTR1_SIZE_8
#define ATTR1_SIZE_16x16   ATTR1_SIZE_16
#define ATTR1_SIZE_32x32   ATTR1_SIZE_32
#define ATTR1_SIZE_64x64   ATTR1_SIZE_64
#define ATTR1_SIZE_16x8    ATTR1_SIZE_8
#define ATTR1_SIZE_32x8    ATTR1_SIZE_16
#define ATTR1_SIZE_32x16   ATTR1_SIZE_32
#define ATTR1_SIZE_64x32   ATTR1_SIZE_64
#define ATTR1_SIZE_8x16    ATTR1_SIZE_8
#define ATTR1_SIZE_8x32    ATTR1_SIZE_16
#define ATTR1_SIZE_16x32   ATTR1_SIZE_32
#define ATTR1_SIZE_32x64   ATTR1_SIZE_64

/* ------------------------------------------------------- bit-field helpers */
#define BFN_PREP(x, name)   ( ((x) << name##_SHIFT) & name##_MASK )
#define BFN_GET(y, name)    ( ((y) & name##_MASK) >> name##_SHIFT )
#define BFN_SET(y, x, name) ( (y) = ((y) & ~name##_MASK) | BFN_PREP(x, name) )

/* ----------------------------------------------------------------- windows */
#define WIN_BG0  0x0001
#define WIN_BG1  0x0002
#define WIN_BG2  0x0004
#define WIN_BG3  0x0008
#define WIN_OBJ  0x0010
#define WIN_ALL  0x001F
#define WIN_BLD  0x0020

/* ---------------------------------------------------------------- blending */
#define BLD_BG0       0x0001
#define BLD_BG1       0x0002
#define BLD_BG2       0x0004
#define BLD_BG3       0x0008
#define BLD_OBJ       0x0010
#define BLD_ALL       0x001F
#define BLD_BACKDROP  0x0020
#define BLD_OFF       0x0000
#define BLD_STD       0x0040
#define BLD_WHITE     0x0080
#define BLD_BLACK     0x00C0
#define BLD_MODE_SHIFT 6
#define BLD_TOP(n)    ((n) & 0x3F)
#define BLD_BOT(n)    (((n) & 0x3F) << 8)
#define BLD_MODE(n)   ((n) << BLD_MODE_SHIFT)
#define BLD_BUILD(top, bot, mode) \
    ( (((bot) & 63) << 8) | (((mode) & 3) << 6) | ((top) & 63) )
#define BLDA_BUILD(eva, evb) ( ((eva) & 31) | (((evb) & 31) << 8) )
#define BLDY_BUILD(ey)       ( (ey) & 31 )

/* --------------------------------------------------------------------- keys */
#define KEY_A       0x0001
#define KEY_B       0x0002
#define KEY_SELECT  0x0004
#define KEY_START   0x0008
#define KEY_RIGHT   0x0010
#define KEY_LEFT    0x0020
#define KEY_UP      0x0040
#define KEY_DOWN    0x0080
#define KEY_R       0x0100
#define KEY_L       0x0200
#define KEY_MASK    0x03FF
#define KEY_ANY     0x03FF
#define KEY_DIR     0x00F0

extern u16 __key_curr, __key_prev;

/* Provided by the platform layer: returns the GBA-style *pressed* mask. */
extern u16 platform_read_keys(void);

INLINE void key_poll(void) {
    __key_prev = __key_curr;
    __key_curr = platform_read_keys() & KEY_MASK;
}
INLINE u32 key_curr_state(void) { return __key_curr; }
INLINE u32 key_prev_state(void) { return __key_prev; }
INLINE u32 key_is_down(u32 key)   { return  __key_curr & key; }
INLINE u32 key_is_up(u32 key)     { return ~__key_curr & key; }
INLINE u32 key_was_down(u32 key)  { return  __key_prev & key; }
INLINE u32 key_was_up(u32 key)    { return ~__key_prev & key; }
INLINE u32 key_transit(u32 key)   { return (__key_curr ^ __key_prev) & key; }
INLINE u32 key_held(u32 key)      { return (__key_curr &  __key_prev) & key; }
INLINE u32 key_hit(u32 key)       { return (__key_curr & ~__key_prev) & key; }
INLINE u32 key_released(u32 key)  { return (~__key_curr & __key_prev) & key; }

/* ------------------------------------------------------------------ colors */
#define CLR_BLACK   0x0000
#define CLR_RED     0x001F
#define CLR_LIME    0x03E0
#define CLR_YELLOW  0x03FF
#define CLR_BLUE    0x7C00
#define CLR_MAG     0x7C1F
#define CLR_CYAN    0x7FE0
#define CLR_WHITE   0x7FFF
#define CLR_SKYBLUE 0x7FEA
#define CLR_ORANGE  0x01FF
#define CLR_ORANGE_ CLR_ORANGE

#define RGB15(r,g,b)      ((r) | ((g) << 5) | ((b) << 10))
#define RGB15_SAFE(r,g,b) (((r) & 31) | (((g) & 31) << 5) | (((b) & 31) << 10))
#define RGB8(r,g,b)       ( (((b) >> 3) << 10) | (((g) >> 3) << 5) | ((r) >> 3) )

/* ------------------------------------------------------------ fixed point */
#define FIX_SHIFT  8
#define FIX_SCALE  (1 << FIX_SHIFT)
#define float2fx(f) ((FIXED)((f) * FIX_SCALE))
#define fx2float(fx) ((fx) / (float)FIX_SCALE)
#define int2fx(n)   ((FIXED)(n) << FIX_SHIFT)
#define fx2int(fx)  ((fx) >> FIX_SHIFT)
INLINE FIXED fxmul(FIXED fa, FIXED fb) { return (fa * fb) >> FIX_SHIFT; }
INLINE FIXED fxdiv(FIXED fa, FIXED fb) { return ((fa) * FIX_SCALE) / (fb); }

#define Q12_SHIFT 12
#define Q12_DIV(a, b) (((a) << Q12_SHIFT) / (b))

/* -------------------------------------------------------------- math tables */
extern const s16 sin_lut[512];
INLINE s32 lu_sin(uint theta) { return sin_lut[(theta >> 7) & 0x1FF]; }
INLINE s32 lu_cos(uint theta) { return sin_lut[((theta >> 7) + 128) & 0x1FF]; }

extern int __qran_seed;
INLINE int sqran(int seed) { int old = __qran_seed; __qran_seed = seed; return old; }
INLINE int qran(void) {
    __qran_seed = (int)((u32)1664525u * (u32)__qran_seed + (u32)1013904223u);
    return (__qran_seed >> 16) & 0x7FFF;
}
INLINE int qran_range(int min, int max) { return (qran() * (max - min) >> 15) + min; }

/* -------------------------------------------------------- memory routines */
INLINE u32 dup8(u8 x)   { return x | (x << 8); }
INLINE u32 dup16(u16 x) { return x | ((u32)x << 16); }

INLINE void *memcpy16(void *dst, const void *src, uint hwcount) {
    u16 *d = (u16*)dst; const u16 *s = (const u16*)src;
    while (hwcount--) *d++ = *s++;
    return dst;
}
INLINE void *memcpy32(void *dst, const void *src, uint wdcount) {
    u32 *d = (u32*)dst; const u32 *s = (const u32*)src;
    while (wdcount--) *d++ = *s++;
    return dst;
}
INLINE void *memset16(void *dst, u16 hw, uint hwcount) {
    u16 *d = (u16*)dst;
    while (hwcount--) *d++ = hw;
    return dst;
}
INLINE void *memset32(void *dst, u32 wd, uint wdcount) {
    u32 *d = (u32*)dst;
    while (wdcount--) *d++ = wd;
    return dst;
}

/* --------------------------------------------------------------------- OAM */
INLINE void obj_copy(OBJ_ATTR *dst, const OBJ_ATTR *src, uint count) {
    while (count--) {
        dst->attr0 = src->attr0;
        dst->attr1 = src->attr1;
        dst->attr2 = src->attr2;
        dst++; src++;
    }
}
INLINE void obj_aff_copy(OBJ_AFFINE *dst, const OBJ_AFFINE *src, uint count) {
    while (count--) {
        dst->pa = src->pa; dst->pb = src->pb;
        dst->pc = src->pc; dst->pd = src->pd;
        dst++; src++;
    }
}
INLINE void oam_copy(OBJ_ATTR *dst, const OBJ_ATTR *src, uint count) {
    u32 *d = (u32*)dst; const u32 *s = (const u32*)src;
    while (count--) { *d++ = *s++; *d++ = *s++; }
}
INLINE void oam_init(OBJ_ATTR *obj, uint count) {
    u32 *dst = (u32*)obj;
    uint nn = count;
    while (nn--) { *dst++ = ATTR0_HIDE; *dst++ = 0; }
    oam_copy(oam_mem, obj, count);
}

INLINE void obj_aff_identity(OBJ_AFFINE *oa) {
    oa->pa = 0x0100; oa->pb = 0;
    oa->pc = 0;      oa->pd = 0x0100;
}
INLINE void obj_aff_scale(OBJ_AFFINE *oa, FIXED sx, FIXED sy) {
    oa->pa = (s16)sx; oa->pb = 0;
    oa->pc = 0;       oa->pd = (s16)sy;
}
INLINE void obj_aff_scale_inv(OBJ_AFFINE *oa, FIXED wx, FIXED wy) {
    oa->pa = (s16)fxdiv(int2fx(1), wx); oa->pb = 0;
    oa->pc = 0;                          oa->pd = (s16)fxdiv(int2fx(1), wy);
}
INLINE void obj_aff_rotscale(OBJ_AFFINE *oa, FIXED sx, FIXED sy, u16 alpha) {
    int ss = lu_sin(alpha), cc = lu_cos(alpha);
    oa->pa = (s16)(cc * sx >> 12); oa->pb = (s16)(-ss * sx >> 12);
    oa->pc = (s16)(ss * sy >> 12); oa->pd = (s16)(cc * sy >> 12);
}


/* ------------------------------------------------------- misc libtonc bits */
#define WRAP(x, min, max) ( ((x) < (min)) ? ((x) - (min) + (max)) : ( ((x) >= (max)) ? ((x) - (max) + (min)) : (x) ) )

INLINE void obj_set_attr(OBJ_ATTR *obj, u16 a0, u16 a1, u16 a2) {
    obj->attr0 = a0; obj->attr1 = a1; obj->attr2 = a2;
}
INLINE void obj_set_pos(OBJ_ATTR *obj, int x, int y) {
    obj->attr0 = (u16)((obj->attr0 & ~ATTR0_Y_MASK) | (y & ATTR0_Y_MASK));
    obj->attr1 = (u16)((obj->attr1 & ~ATTR1_X_MASK) | (x & ATTR1_X_MASK));
}
/* fill [left,right) x [top,bottom) of a 32-wide screenblock */
INLINE void se_rect(SCR_ENTRY *sbb, int left, int top, int right, int bottom, SCR_ENTRY se) {
    for (int iy = top; iy < bottom; iy++)
        for (int ix = left; ix < right; ix++)
            sbb[iy * 32 + ix] = se;
}

/* GBA BIOS ArcTan2 (SWI 0x0A): returns 0..0xFFFF for a full turn. Implemented in tonc_shim.c. */
s16 ArcTan2(s32 x, s32 y);

/* libtonc's cycle profiler used by the DEBUG overlay: not meaningful here. */
INLINE void profile_start(void) {}
INLINE u32  profile_stop(void)  { return 0; }

/* tilemap helpers */
INLINE void se_plot(SCR_ENTRY *sbb, int x, int y, SCR_ENTRY se) { sbb[y * 32 + x] = se; }
INLINE void se_fill(SCR_ENTRY *sbb, SCR_ENTRY se) { for (int i = 0; i < 1024; i++) sbb[i] = se; }

/* ------------------------------------------------------------------- colors */
void clr_blend_fast(COLOR *srca, COLOR *srcb, COLOR *dst, uint nclrs, u32 alpha);

/* --------------------------------------------------- interrupts (emulated) */
enum eIrqIndex {
    II_VBLANK = 0, II_HBLANK, II_VCOUNT, II_TIMER0, II_TIMER1, II_TIMER2,
    II_TIMER3, II_SERIAL, II_DMA0, II_DMA1, II_DMA2, II_DMA3, II_KEYPAD,
    II_GAMEPAK, II_MAX
};
typedef void (*fnptr)(void);
void irq_init(fnptr isr);
fnptr irq_set(enum eIrqIndex id, fnptr isr, int prio);
void irq_enable(enum eIrqIndex id);
void irq_disable(enum eIrqIndex id);

/* Frame boundary: emulates "wait for VBlank + run the VBlank ISR + draw". */
void VBlankIntrWait(void);

#endif /* TONC_SHIM_H */
