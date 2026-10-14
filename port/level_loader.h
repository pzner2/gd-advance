/*
 * level_loader.h - level loading / decompression API of the port.
 *
 * Also a thin facade: the level format and its decoder are the ORIGINAL ones
 * (src/level_routines.c, src/sprite_loading.c, levels/<name>/, tools of the repo's
 * export_levels.py), unchanged, so every level in the game stays loadable.
 *
 * Level data format (as produced by export_levels.py)
 *   levels/<name>/l1.s, l2.s   two block layers, each a stream of 32-bit words holding
 *                              RLE packets, MSB first:
 *                                [4 bits: value width-1][value][4 bits: run width-1][run-1]
 *                              decoded one column of <level height> blocks at a time
 *                              (decompress_column) into level_buffer[layer][].
 *   levels/<name>/SP.s         sprite (object) table, sorted by x, streamed by load_objects()
 *   levels/<name>/properties.c colours, game mode, speed, height, width, song id, name, ...
 *   levels/includes.c          level_defines[id][4] = { l1, l2, sprites, properties }
 *
 * level_buffer is a 32-column ring buffer (LEVEL_BUFFER_WIDTH) that is refilled as the
 * camera scrolls; obtain_block(x, y, layer) addresses it by pixel coordinates.
 */
#ifndef LEVEL_LOADER_H
#define LEVEL_LOADER_H

#include "shim/tonc.h"
#include "defines.h"
#include "memory.h"
#include "levels.h"
#include "level_routines.h"
#include "sprite_loading.h"
#include "collision.h"

/* Index of each stream inside level_defines[id][] (levels/includes.h) */
#define LEVEL_DEF_L1         L1_DATA_INDEX
#define LEVEL_DEF_L2         L2_DATA_INDEX
#define LEVEL_DEF_SPRITES    SPRITE_DATA_INDEX
#define LEVEL_DEF_PROPERTIES LEVEL_PROPERTIES_INDEX

/* Prepare level `id`: reset state, point the RLE readers at its streams, decode the
 * first screen into level_buffer and stream in the first objects. */
static inline void level_loader_load(u32 id)
{
    load_level(id);
}

/* Decode the first 16 columns of both layers (called by load_level / reset_level). */
static inline void level_loader_decompress_first_screen(void)
{
    decompress_first_screen();
}

/* Keep level_buffer / tilemaps in step with the camera (called from the frame's VBlank step). */
static inline void level_loader_scroll(void)
{
    screen_scroll_load();
}

/* Metatile id at a pixel position of a layer (0 = empty). */
static inline u16 level_loader_block_at(u32 x, u32 y, u32 layer)
{
    return obtain_block(x, y, layer);
}

/* Start-up integrity check of all level data as linked into the program (see level_loader.c).
 * Returns 0 when every level's layer-1 / layer-2 / object stream matches the build-time
 * CRC-32 table, otherwise the 1-based number of the first level that does not. */
int level_loader_verify(void);

/* Number of levels in level_defines[]. */
u32 level_loader_count(void);

/* Level geometry of the loaded level, in blocks. */
extern u8  curr_level_height;
extern u32 curr_level_width;

#endif /* LEVEL_LOADER_H */
