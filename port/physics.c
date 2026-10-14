/*
 * physics.c - port-level support for the (unchanged) Geometry Dash Advance physics.
 *
 * The physics itself - player movement, gravity, jump arcs, hitboxes, portals, pads,
 * orbs, slopes and death checks - is the original C code (src/player.c,
 * src/collision.c, include/physics_defines.h), shared byte for byte with the GBA
 * game except for two bounds-check fixes in collision.c.  What can differ on another
 * CPU / compiler is the arithmetic underneath it, so this file
 *
 *   1. refuses to build if the toolchain does not provide the integer semantics the
 *      physics code was written for (compile-time assertions), and
 *   2. provides physics_selftest(), run before the game starts, which checks the
 *      small set of routines the port had to re-implement (step_divide, blend_clr,
 *      ArcTan2, the sine table, the random generator, the fixed-point macros) and
 *      the double -> integer conversions the jump code performs at run time.
 *
 * physics_selftest() touches no game state, so it can run before anything else.
 */
#include "physics.h"
#include "math.h"                    /* the game's own header: step_divide(), blend_clr() */

/* ------------------------------------------------- build-time conformance */
_Static_assert(sizeof(s32) == 4 && sizeof(u32) == 4, "s32/u32 must be 32 bits");
_Static_assert(sizeof(s64) == 8 && sizeof(u64) == 8, "s64/u64 must be 64 bits (player_x, scroll_x)");
_Static_assert(sizeof(s16) == 2 && sizeof(u16) == 2 && sizeof(u8) == 1, "s16/u16/u8 widths");
_Static_assert(sizeof(int) == 4, "int must be 32 bits");
_Static_assert((-8 >> 1) == -4, "right shift of negative values must be arithmetic (step_divide, fixed point)");
_Static_assert((-7 / 2) == -3 && (-7 % 2) == -1, "integer division must truncate toward zero");
_Static_assert(SUBPIXEL_BITS == 16, "positions are 16.16 fixed point");
_Static_assert(NUM_STEPS == 4 && NUM_DUAL_STEPS == 2, "physics sub-steps (step_divide only handles 2 and 4)");

/* --------------------------------------------------------------- self-test */
enum {
    ST_STEP_DIVIDE  = 1 << 0,
    ST_FIXED_MUL    = 1 << 1,
    ST_BLEND        = 1 << 2,
    ST_ARCTAN       = 1 << 3,
    ST_SINE         = 1 << 4,
    ST_RANDOM       = 1 << 5,
    ST_JUMP_CONST   = 1 << 6,
    ST_SOFTFLOAT    = 1 << 7,
    ST_WIDE_MATH    = 1 << 8,
};

int physics_selftest(void)
{
    int bad = 0;

    /* step_divide: >>1 for 2 steps, >>2 for 4 steps (arithmetic), unchanged otherwise */
    if (step_divide(-1000, 4) != -250 || step_divide(-1001, 4) != -251 ||
        step_divide(1001, 4) != 250 || step_divide(-7, 2) != -4 ||
        step_divide(7, 2) != 3 || step_divide(5, 1) != 5)
        bad |= ST_STEP_DIVIDE;

    /* 16.16 fixed-point multiply with a 64-bit intermediate, truncating toward zero */
    if (FIXED_MUL_LONG(0x6b21, 0x10000) != 0x6b21 ||
        FIXED_MUL_LONG(-3, 0x8000) != -1 ||
        FIXED_MUL_LONG(0x7FFFFFFF, 0x20000) != 0xFFFFFFFELL ||
        FIXED_MUL_LONG(-0x6b21, 0xF000) != -25710)
        bad |= ST_FIXED_MUL;

    /* blend_clr(a, b, w) = a + (b - a) * w / 32 on all three 5-bit channels */
    if (blend_clr(0x0000, 0x7FFF, 0)  != 0x0000 || blend_clr(0x0000, 0x7FFF, 32) != 0x7FFF ||
        blend_clr(0x0000, 0x7FFF, 16) != 0x3DEF || blend_clr(0x7FFF, 0x0000, 16) != 0x3DEF ||
        blend_clr(RGB15(31, 0, 0), RGB15(0, 0, 31), 8) != (u16)RGB15(23, 0, 7))
        bad |= ST_BLEND;

    /* BIOS ArcTan2 (used for orb / dash directions): 0..0xFFFF = full turn */
    if (ArcTan2(1, 0) != 0 || ArcTan2(0, 1) != 0x4000 ||
        (u16)ArcTan2(-1, 0) != 0x8000 || (u16)ArcTan2(0, -1) != 0xC000 ||
        ArcTan2(1000, 1000) != 0x2000 || (u16)ArcTan2(-1000, 1000) != 0x6000)
        bad |= ST_ARCTAN;

    /* libtonc sine table: Q12, 512 entries over 0..0xFFFF */
    if (lu_sin(0) != 0 || lu_sin(0x4000) != 4096 || lu_sin(0x8000) != 0 ||
        lu_sin(0xC000) != -4096 || lu_cos(0) != 4096 || lu_cos(0x8000) != -4096 ||
        lu_sin(0x2000) != 2896 || lu_sin(0x0080) != 50)
        bad |= ST_SINE;

    /* libtonc's quick random generator: same sequence as on the GBA */
    {
        int old = sqran(1);
        int a = qran(), b = qran(), c = qran();
        sqran(old);
        if (a != 15496 || b != 24200 || c != 278)
            bad |= ST_RANDOM;
    }

    /* the physics constants are sqrt() expressions folded at compile time */
    if ((s32)(CUBE_FIRST_JUMP_SPEED) != 349103 || (s32)(CUBE_JUMP_SPEED) != 353026)
        bad |= ST_JUMP_CONST;

    /* cube_gamemode() does  player_y_speed = -(double speed) * sign  at run time (soft float on the CPU) */
    {
        volatile double speed = CUBE_FIRST_JUMP_SPEED;
        volatile s8 up = 1, down = -1;
        s32 v1 = (s32)(-(speed) * up);
        s32 v2 = (s32)(-(speed) * down);
        volatile double frac = 2.75;
        if (v1 != -349103 || v2 != 349103 || (s32)(-frac) != -2 || (s32)frac != 2)
            bad |= ST_SOFTFLOAT;
    }

    /* 64-bit positions: player_x is s64 and scroll limits are shifted by SUBPIXEL_BITS */
    {
        volatile s64 x = (s64)10000 << SUBPIXEL_BITS;           /* 10000 px */
        volatile s64 neg = -65537;
        if ((x >> SUBPIXEL_BITS) != 10000 || (neg >> 16) != -2 ||
            ((s64)0x7FFFFFFF * 4 >> 16) != 131071 || (u64)((u64)1 << 40) != 0x10000000000ULL)
            bad |= ST_WIDE_MATH;
    }

    return bad;
}
