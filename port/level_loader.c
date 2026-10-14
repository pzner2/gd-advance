/*
 * level_loader.c - level data integrity check of the port.
 *
 * The level format and its decoder are the original ones (src/level_routines.c,
 * src/sprite_loading.c, levels/<name>/*.s) - unchanged, and verified against an
 * independent decoder for all 46 levels (tests/level_check.py).  What can still go
 * wrong on a new target is the *linking*: the level table level_defines[] is an array of
 * absolute addresses that the Ndless loader has to relocate, and the data is
 * ~1 MB of assembler output.  So before the game starts, level_loader_verify()
 * recomputes the size and CRC-32 of every level's three streams (layer 1, layer 2,
 * objects) from the data exactly as it sits in memory and compares them with the table
 * generated from the assembler sources at build time (port/level_checks.h,
 * tools/gen_level_checks.py).  It touches no game state and takes a few milliseconds.
 */
#include "level_loader.h"
#include "includes.h"                 /* level_defines[], LEVEL_COUNT */
#include "level_checks.h"             /* generated: level_checks[] */

_Static_assert(sizeof(level_checks) / sizeof(level_checks[0]) == LEVEL_COUNT,
               "port/level_checks.h is out of date: run tools/gen_level_checks.py");

static u32 crc_table[256];

static void crc_init(void)
{
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc_table[i] = c;
    }
}

static u32 crc32(const u8 *p, u32 n)
{
    u32 c = 0xFFFFFFFFu;
    while (n--) c = crc_table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

u32 level_loader_count(void)
{
    return LEVEL_COUNT;
}

int level_loader_verify(void)
{
    crc_init();
    for (u32 id = 0; id < LEVEL_COUNT; id++) {
        for (int s = 0; s < 3; s++) {
            const u8 *data = (const u8 *)level_defines[id][s];
            if (!data) return (int)(id + 1);
            if (crc32(data, level_checks[id].bytes[s]) != level_checks[id].crc[s]) return (int)(id + 1);
        }
        if (!level_defines[id][LEVEL_PROPERTIES_INDEX]) return (int)(id + 1);
    }
    return 0;
}
