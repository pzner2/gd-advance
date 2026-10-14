/* level_verify_test.c - level_loader_verify() must pass on intact data and name the level when data is damaged. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tonc.h"
#include "includes.h"
#include "level_loader.h"

static int failures;
#define CHECK(c, msg) do { if (c) printf("  ok    %s\n", msg); else { printf("  FAIL  %s\n", msg); failures++; } } while (0)

int main(void)
{
    CHECK(level_loader_count() > 31, "the level table is not empty (the checks below use levels 7, 12 and 30)");
    CHECK(level_loader_verify() == 0, "intact data passes");

    /* one flipped bit in the middle of a level's layer-1 stream */
    const u16 *orig = level_defines[7][0];
    u8 *copy = malloc(5000); memcpy(copy, orig, 5000);
    copy[1234] ^= 0x10;
    level_defines[7][0] = (const u16 *)copy;
    CHECK(level_loader_verify() == 8, "bit flip in level 7 layer 1 is reported as level 7 (code 8)");
    level_defines[7][0] = orig;

    /* damaged last byte of an object stream */
    const u16 *spr = level_defines[30][2];
    u8 *copy2 = malloc(20000); memcpy(copy2, spr, 20000);
    copy2[0] ^= 0x01;
    level_defines[30][2] = (const u16 *)copy2;
    CHECK(level_loader_verify() == 31, "damaged object stream of level 30 is reported (code 31)");
    level_defines[30][2] = spr;

    /* a pointer the loader failed to relocate (null) */
    const u16 *l2 = level_defines[12][1];
    level_defines[12][1] = NULL;
    CHECK(level_loader_verify() == 13, "null table entry of level 12 is reported (code 13)");
    level_defines[12][1] = l2;

    CHECK(level_loader_verify() == 0, "passes again after restoring the data");
    printf("%s\n", failures ? "SOME LEVEL VERIFY TESTS FAILED" : "ALL LEVEL VERIFY TESTS PASSED");
    return failures != 0;
}
